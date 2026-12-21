#!/usr/bin/env python3
"""Interface language change with a real relaunch, on Linux (establish-chromium-
fork task 4.3, localization/changing-the-interface-language#switch-to-english).

The browser test ChangeInterfaceLanguageTest covers the same steps, but the
test launcher replaces the relaunch itself (starting the new browser process).
This script lets the browser relaunch for real, in a container:

  1. VietBrowser starts in Vietnamese (LANGUAGE=vi, a new profile) under Xvfb
     with openbox, with two windows: three tabs (two local pages and
     settings > Languages), and one tab (a third local page).
  2. In settings, English's menu, "Display VietBrowser in this language" is
     chosen, and the Relaunch button pressed.
  3. The first browser process exits and the relaunched one starts on its
     own. Its windows, their tabs and its interface language are read.

The browser is driven over the DevTools protocol on a fixed port
(--remote-debugging-port), which the relaunched browser keeps, with a small
WebSocket client from the standard library: the build image has no other
Python packages. Nothing leaves the machine (the container has no network).

Usage (host):
  relaunch_test.py --target linux-dev
Exit status: 0 if the check passed, 1 if not, 2 if it could not run. Report
and screenshots: $VB_CHROMIUM_ROOT/logs/relaunch-<time>/.
"""
from __future__ import annotations

import argparse
import base64
import http.server
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
MOUNT = "/chromium"
PORT = 9333

HELPERS = r"""
  function deepFind(root, selector) {
    const found = root.querySelector(selector);
    if (found) return found;
    for (const element of root.querySelectorAll('*')) {
      if (element.shadowRoot) {
        const inner = deepFind(element.shadowRoot, selector);
        if (inner) return inner;
      }
    }
    return null;
  }
  async function waitFor(selector) {
    const deadline = performance.now() + 15000;
    while (performance.now() < deadline) {
      const element = deepFind(document, selector);
      if (element && element.checkVisibility()) return element;
      await new Promise(resolve => setTimeout(resolve, 50));
    }
    return null;
  }
"""

CHOOSE_ENGLISH = HELPERS + r"""
  (async () => {
    const more = await waitFor('[id^="more-en"]');
    if (!more) return 'no English entry in the language list';
    more.click();
    const item = await waitFor('#uiLanguageItem');
    if (!item) return 'no "display in this language" item in English\'s menu';
    const label = item.innerText.trim();
    item.click();
    const relaunch = await waitFor('#restartButton');
    if (!relaunch) return 'no relaunch button after choosing English: ' + label;
    return label + ' | ' + relaunch.innerText.trim();
  })()
"""

EXPLAINED = HELPERS + r"""
  (async () => ((await waitFor('.explain-selected')) || {}).innerText || '')()
"""


class TestError(Exception):
    pass


class PageServer:
    """Local pages, each titled with its path."""

    def __init__(self) -> None:
        class Handler(http.server.BaseHTTPRequestHandler):
            def do_GET(self) -> None:  # noqa: N802 (http.server's name)
                body = f"<title>{self.path}</title>{self.path}".encode()
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *args) -> None:
                pass

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.port = self.server.server_address[1]
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def url(self, path: str) -> str:
        return f"http://127.0.0.1:{self.port}{path}"


class Socket:
    """One DevTools WebSocket connection (text frames only)."""

    def __init__(self, ws_url: str) -> None:
        path = ws_url.split(f":{PORT}", 1)[1]
        self.sock = socket.create_connection(("127.0.0.1", PORT), timeout=30)
        key = base64.b64encode(os.urandom(16)).decode()
        self.sock.sendall((f"GET {path} HTTP/1.1\r\nHost: 127.0.0.1:{PORT}\r\n"
                           "Upgrade: websocket\r\nConnection: Upgrade\r\n"
                           f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n"
                           ).encode())
        self.buf = b""
        while b"\r\n\r\n" not in self.buf:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise TestError(f"no WebSocket answer from {ws_url}")
            self.buf += chunk
        head, self.buf = self.buf.split(b"\r\n\r\n", 1)
        if b" 101 " not in head.split(b"\r\n", 1)[0]:
            raise TestError(f"WebSocket refused: {head[:200]!r}")
        self.next_id = 0

    def _send(self, obj: dict) -> None:
        data = json.dumps(obj).encode()
        mask = os.urandom(4)
        n = len(data)
        if n < 126:
            head = bytes([0x81, 0x80 | n])
        elif n < 65536:
            head = bytes([0x81, 0x80 | 126]) + struct.pack(">H", n)
        else:
            head = bytes([0x81, 0x80 | 127]) + struct.pack(">Q", n)
        self.sock.sendall(head + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(data)))

    def _need(self, k: int) -> None:
        while len(self.buf) < k:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise EOFError
            self.buf += chunk

    def _recv(self) -> dict:
        self._need(2)
        n = self.buf[1] & 0x7F
        off = 2
        if n == 126:
            self._need(4)
            n, off = struct.unpack(">H", self.buf[2:4])[0], 4
        elif n == 127:
            self._need(10)
            n, off = struct.unpack(">Q", self.buf[2:10])[0], 10
        self._need(off + n)
        message, self.buf = self.buf[off:off + n], self.buf[off + n:]
        return json.loads(message)

    def call(self, method: str, params: dict | None = None) -> dict:
        self.next_id += 1
        self._send({"id": self.next_id, "method": method, "params": params or {}})
        while True:
            message = self._recv()
            if message.get("id") == self.next_id:
                if "error" in message:
                    raise TestError(f"{method}: {message['error']}")
                return message.get("result", {})

    def evaluate(self, expression: str):
        result = self.call("Runtime.evaluate", {"expression": expression,
                                                "awaitPromise": True,
                                                "returnByValue": True})
        if "exceptionDetails" in result:
            raise TestError(f"script failed: {result['exceptionDetails']}")
        return result.get("result", {}).get("value")

    def close(self) -> None:
        self.sock.close()


def devtools(path: str):
    return json.load(urllib.request.urlopen(f"http://127.0.0.1:{PORT}{path}", timeout=2))


def wait_for_devtools(seconds: float) -> dict:
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        try:
            return devtools("/json/version")
        except OSError:
            time.sleep(0.2)
    raise TestError(f"no DevTools endpoint on port {PORT} after {seconds} s")


def pages() -> list[dict]:
    return [t for t in devtools("/json/list") if t.get("type") == "page"]


def windows_and_tabs(browser_ws: Socket, page_server: PageServer) -> list[list[str]]:
    """Each window's tabs, as paths for local pages and addresses otherwise,
    sorted (the DevTools target list is not in tab order)."""
    windows: dict[int, list[str]] = {}
    for page in pages():
        window = browser_ws.call("Browser.getWindowForTarget",
                                 {"targetId": page["id"]})["windowId"]
        url = page["url"]
        prefix = f"http://127.0.0.1:{page_server.port}"
        windows.setdefault(window, []).append(url[len(prefix):] if url.startswith(prefix)
                                              else url)
    return sorted(sorted(tabs) for tabs in windows.values())


def wait_for_page(prefix: str, seconds: float = 20) -> dict:
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        for page in pages():
            if page["url"].startswith(prefix):
                return page
        time.sleep(0.2)
    raise TestError(f"no tab with {prefix}; tabs: {[page['url'] for page in pages()]}")


def inside(args: argparse.Namespace) -> int:
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    binary = Path(MOUNT) / "src" / "out" / args.target / "vietbrowser"
    work = Path(tempfile.mkdtemp(prefix="vb-relaunch-"))
    framebuffer = Path(tempfile.mkdtemp(prefix="vb-relaunch-fb-"))
    display = ":%d" % (60 + os.getpid() % 30)
    home = work / "home"
    for folder in ("config", "cache", "data"):
        (home / folder).mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, DISPLAY=display, HOME=str(home),
               XDG_CONFIG_HOME=str(home / "config"), XDG_CACHE_HOME=str(home / "cache"),
               XDG_DATA_HOME=str(home / "data"), LANGUAGE="vi", LANG="en_US.UTF-8")
    helpers = [subprocess.Popen(["Xvfb", display, "-screen", "0", "1280x800x24",
                                 "-nolisten", "tcp", "-fbdir", str(framebuffer)],
                                env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)]
    started = time.monotonic()
    report: dict = {"steps": {}}

    def screenshot(name: str) -> None:
        sys.path.insert(0, str(HERE))
        import traffic_test  # noqa: PLC0415

        (out / f"{name}.png").write_bytes(traffic_test.xwd_to_png(
            (framebuffer / "Xvfb_screen0").read_bytes()))

    first = None
    try:
        deadline = time.monotonic() + 20
        while not Path(f"/tmp/.X11-unix/X{display[1:]}").exists():
            if time.monotonic() > deadline:
                raise TestError("Xvfb did not start")
            time.sleep(0.2)
        helpers.append(subprocess.Popen(["openbox"], env=env, stdout=subprocess.DEVNULL,
                                        stderr=subprocess.DEVNULL))
        server = PageServer()
        profile = work / "profile"
        log = open(out / "browser.log", "w")
        first = subprocess.Popen(
            [str(binary), f"--remote-debugging-port={PORT}", f"--user-data-dir={profile}",
             "--no-first-run", "--ozone-platform=x11", "--password-store=basic",
             server.url("/one"), server.url("/two")],
            env=env, stdout=log, stderr=subprocess.STDOUT)
        version = wait_for_devtools(30)
        wait_for_page(server.url("/two"))
        browser_ws = Socket(version["webSocketDebuggerUrl"])
        # The command line does not open chrome:// pages; DevTools adds the
        # settings tab to the first window, then opens the second window.
        browser_ws.call("Target.createTarget", {"url": "chrome://settings/languages"})
        settings_page = wait_for_page("chrome://settings/languages")
        browser_ws.call("Target.createTarget", {"url": server.url("/three"),
                                                "newWindow": True})
        wait_for_page(server.url("/three"))
        time.sleep(1)
        before = windows_and_tabs(browser_ws, server)
        settings = Socket(settings_page["webSocketDebuggerUrl"])
        lang_before = settings.evaluate("document.documentElement.lang")
        chosen = settings.evaluate(CHOOSE_ENGLISH)
        screenshot("1-english-chosen")
        report["steps"]["before"] = {"interface_language": lang_before,
                                     "windows": before, "menu_and_button": chosen}
        settings.call("Runtime.evaluate", {"expression": HELPERS +
                                           "deepFind(document, '#restartButton').click()"})
        settings.close()
        browser_ws.close()
        try:
            first.wait(60)
        except subprocess.TimeoutExpired as error:
            raise TestError("the first browser process did not exit after Relaunch") from error
        report["steps"]["first_process_exit_code"] = first.returncode

        # The relaunched browser: started by the first one, not by this script.
        version = wait_for_devtools(60)
        browser_ws = Socket(version["webSocketDebuggerUrl"])
        settings_page = wait_for_page("chrome://settings/languages", 30)
        wait_for_page(server.url("/three"), 30)
        time.sleep(1)
        after = windows_and_tabs(browser_ws, server)
        browser_ws.call("Target.activateTarget", {"targetId": settings_page["id"]})
        settings = Socket(settings_page["webSocketDebuggerUrl"])
        lang_after = settings.evaluate(
            HELPERS + "(async () => { await waitFor('settings-ui');"
            " return document.documentElement.lang; })()")
        explained = settings.evaluate(EXPLAINED)
        # The relaunched browser process: a new one with the same profile, not
        # one of its child processes (which have --type=).
        relaunched = []
        for pid in subprocess.run(["pgrep", "-f", "--", f"--user-data-dir={profile}"],
                                  capture_output=True, text=True).stdout.split():
            try:
                # Child processes rewrite their title, so the arguments may be
                # one string with spaces.
                arguments = Path(f"/proc/{pid}/cmdline").read_bytes()
            except OSError:
                continue
            if int(pid) != first.pid and b"--type=" not in arguments:
                relaunched.append(int(pid))
        screenshot("2-after-relaunch")
        report["steps"]["after"] = {"interface_language": lang_after, "windows": after,
                                    "settings_explains": explained,
                                    "relaunched_browser_pids": relaunched}
        expected = sorted([["/three"], sorted(["/one", "/two", "chrome://settings/languages"])])
        checks = {
            "started_in_vietnamese": lang_before == "vi",
            "menu_names_vietbrowser": "VietBrowser" in (chosen or ""),
            "two_windows_before": before == expected,
            "relaunched_by_itself": len(relaunched) == 1,
            "same_windows_and_tabs_after": after == expected,
            "english_after": (lang_after or "").startswith("en"),
            "settings_in_english": "This language is used to display menus" in (explained or ""),
        }
        report["checks"] = checks
        report["passed"] = all(checks.values())
        settings.close()
        browser_ws.close()
    except (TestError, OSError, EOFError) as error:
        report["error"] = str(error)
        report["passed"] = False
    finally:
        subprocess.run(["pkill", "-f", "--", f"--user-data-dir={work / 'profile'}"],
                       capture_output=True)
        if first and first.poll() is None:
            first.kill()
        for helper in reversed(helpers):
            helper.terminate()
        shutil.rmtree(framebuffer, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)
    report["seconds"] = round(time.monotonic() - started, 1)
    (out / "report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2))
    print(f"{'PASS' if report['passed'] else 'FAIL'}  switch-to-english with a real "
          f"relaunch: {json.dumps(report, ensure_ascii=False)}", flush=True)
    if "error" in report:
        return 2 if "steps" not in report or not report["steps"] else 1
    return 0 if report["passed"] else 1


def host(args: argparse.Namespace) -> int:
    root = os.environ.get("VB_CHROMIUM_ROOT")
    if not root:
        print("relaunch_test.py: VB_CHROMIUM_ROOT is not set", file=sys.stderr)
        return 2
    stamp = time.strftime("%Y%m%d-%H%M%S")
    command = [sys.executable, str(HERE / "build_env.py"), "run", "--network", "none",
               "--browser-sandbox", "--", "python3", str(HERE / "relaunch_test.py"),
               "--inside", "--target", args.target, "--out", f"{MOUNT}/logs/relaunch-{stamp}"]
    started = time.monotonic()
    code = subprocess.run(command).returncode
    print(f"relaunch_test.py: exit {code}, report "
          f"{Path(root) / 'logs' / f'relaunch-{stamp}' / 'report.json'} "
          f"({time.monotonic() - started:.0f} s)")
    return code


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--target", default="linux-dev")
    parser.add_argument("--inside", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--out", help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    return inside(args) if args.inside else host(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
