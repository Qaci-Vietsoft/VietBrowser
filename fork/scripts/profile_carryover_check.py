"""Whether a browser profile carries over to a build with another program name
(rebrand-addresses-and-program-name tasks 4.3 and 4.4; spec program-file-name,
"The profile survives the new program name").

  profile_carryover_check.py PROGRAM add|find [--user-data-dir DIR] [--headless]
                             [--extension DIR [--folder-dialog SCRIPT.ps1]]

Standard library only: it runs with the Python of the desktop image
(desktop_image.py profile, in a container of each image) and of the Windows
VM (tools/windows-vm/guest/program-name-check.ps1, in the desktop session).

Starts PROGRAM with a DevTools port and, through the browser's own pages and
their APIs:
  add   adds the bookmark "VietBrowser profile check" (https://example.test/)
        and, with --extension, turns developer mode on and loads the unpacked
        extension DIR as a user does with "Load unpacked": SCRIPT.ps1 fills in
        the folder dialog (Windows UI Automation), given the folder and the
        program;
  find  looks for them.
Without --user-data-dir the browser uses its own default profile folder. The
program and the profile folder that chrome://version shows are part of the
result. The browser is then closed as a user's exit does, so the profile is
written. Prints one JSON line; "found" is true when the bookmark (and, with
--extension, the extension, enabled) are there.
"""
from __future__ import annotations

import argparse
import base64
import json
import os
import socket
import struct
import subprocess
import sys
import time
import urllib.request

TITLE, URL = "VietBrowser profile check", "https://example.test/"
EXTENSION_NAME = "VietBrowser profile check extension"
PORT = 9334


class DevTools:
    """A minimal DevTools client over a WebSocket (no masking on reads, text frames)."""

    def __init__(self, ws_url: str):
        path = ws_url.split(str(PORT), 1)[1]
        self.sock = socket.create_connection(("127.0.0.1", PORT), timeout=10)
        key = base64.b64encode(os.urandom(16)).decode()
        self.sock.sendall((f"GET {path} HTTP/1.1\r\nHost: 127.0.0.1:{PORT}\r\n"
                           "Upgrade: websocket\r\nConnection: Upgrade\r\n"
                           f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
        buf = b""
        while b"\r\n\r\n" not in buf:
            buf += self.sock.recv(4096)
        self.buf = buf.split(b"\r\n\r\n", 1)[1]
        self.next_id = 0

    def _need(self, k: int) -> None:
        while len(self.buf) < k:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise EOFError("the browser closed DevTools")
            self.buf += chunk

    def _recv(self) -> dict:
        self._need(2)
        n, off = self.buf[1] & 0x7F, 2
        if n == 126:
            self._need(4)
            n, off = struct.unpack(">H", self.buf[2:4])[0], 4
        elif n == 127:
            self._need(10)
            n, off = struct.unpack(">Q", self.buf[2:10])[0], 10
        self._need(off + n)
        msg, self.buf = self.buf[off:off + n], self.buf[off + n:]
        return json.loads(msg)

    def send(self, method: str, params: dict | None = None) -> int:
        self.next_id += 1
        data = json.dumps({"id": self.next_id, "method": method, "params": params or {}}).encode()
        mask = os.urandom(4)
        n = len(data)
        if n < 126:
            head = bytes([0x81, 0x80 | n])
        elif n < 65536:
            head = bytes([0x81, 0x80 | 126]) + struct.pack(">H", n)
        else:
            head = bytes([0x81, 0x80 | 127]) + struct.pack(">Q", n)
        self.sock.sendall(head + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(data)))
        return self.next_id

    def wait(self, call_id: int, method: str, timeout: float = 30) -> dict:
        self.sock.settimeout(timeout)
        try:
            while True:
                msg = self._recv()
                if msg.get("id") == call_id:
                    if "error" in msg:
                        raise RuntimeError(f"{method}: {msg['error']}")
                    return msg.get("result", {})
        finally:
            self.sock.settimeout(10)

    def call(self, method: str, params: dict | None = None, timeout: float = 30) -> dict:
        return self.wait(self.send(method, params), method, timeout)

    @staticmethod
    def value(result: dict):
        if "exceptionDetails" in result:
            details = result["exceptionDetails"]
            raise RuntimeError(details.get("exception", {}).get("description", details.get("text")))
        return result["result"].get("value")

    def evaluate(self, expression: str, timeout: float = 30):
        return self.value(self.call("Runtime.evaluate", {
            "expression": expression, "awaitPromise": True, "returnByValue": True}, timeout))

    def open(self, url: str, ready: str) -> None:
        """Navigates the tab to `url` and waits until `ready` is true there."""
        self.call("Page.navigate", {"url": url})
        deadline = time.time() + 20
        while time.time() < deadline:
            try:
                if self.evaluate(ready):
                    return
            except RuntimeError:
                pass
            time.sleep(0.25)
        raise RuntimeError(f"{url} did not get ready")


def extension_info(tools: DevTools):
    found = tools.evaluate(
        "chrome.developerPrivate.getExtensionsInfo({includeDisabled: true, includeTerminated: true})"
        f".then(list => list.filter(e => e.name === {json.dumps(EXTENSION_NAME)})"
        ".map(e => ({id: e.id, state: e.state, location: e.location, path: e.prettifiedPath})))")
    return found[0] if found else None


def run(args: argparse.Namespace, browser: subprocess.Popen, result: dict) -> None:
    ws_url = None
    for _ in range(150):
        try:
            with urllib.request.urlopen(f"http://127.0.0.1:{PORT}/json/list", timeout=1) as r:
                pages = json.load(r)
            ws_url = next(p["webSocketDebuggerUrl"] for p in pages if p["type"] == "page")
            break
        except Exception:  # not listening yet, or no page yet
            # Exit code 0 before the port answers: the program started a new
            # copy of itself (on Windows, without administrator rights).
            if browser.poll() is not None:
                if browser.returncode != 0:
                    raise RuntimeError(f"the browser exited with {browser.returncode}")
                result["relaunched"] = True
            time.sleep(0.2)
    if not ws_url:
        raise RuntimeError("the browser gave no DevTools page")
    tools = DevTools(ws_url)
    tools.call("Page.enable")

    # The page fills in the two paths after it loads.
    tools.open("chrome://version/", "!!document.getElementById('profile_path')")
    deadline = time.time() + 10
    while True:
        shown = tools.evaluate("({program: document.getElementById('executable_path').textContent,"
                               " profile: document.getElementById('profile_path').textContent})")
        if (shown["program"] and shown["profile"]) or time.time() > deadline:
            break
        time.sleep(0.25)
    result["executable"], result["profile_path"] = shown["program"], shown["profile"]

    tools.open("chrome://bookmarks/", "!!(window.chrome && chrome.bookmarks)")
    if args.mode == "add":
        tools.evaluate(f"chrome.bookmarks.create({{parentId: '1', title: {json.dumps(TITLE)}, "
                       f"url: {json.dumps(URL)}}}).then(b => b.id)")
    result["bookmarks"] = tools.evaluate(
        f"chrome.bookmarks.search({{url: {json.dumps(URL)}}}).then(r => r.map(b => b.title))")
    found = TITLE in result["bookmarks"]

    if args.extension:
        tools.open("chrome://extensions/", "!!(window.chrome && chrome.developerPrivate)")
        if args.mode == "add" and not extension_info(tools):
            tools.evaluate("chrome.developerPrivate.updateProfileConfiguration({inDeveloperMode: true})")
            # "Load unpacked" opens the folder dialog and answers when it closes.
            pending = tools.send("Runtime.evaluate", {
                "expression": "chrome.developerPrivate.loadUnpacked({failQuietly: true, "
                              "populateError: true}).then(error => error || null)",
                "awaitPromise": True, "returnByValue": True})
            dialog = subprocess.run(
                ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                 args.folder_dialog, "-Path", os.path.abspath(args.extension),
                 "-Program", os.path.abspath(args.program)],
                capture_output=True, text=True, timeout=120)
            result["folder_dialog"] = (dialog.stdout + dialog.stderr).strip()[-600:]
            load_error = DevTools.value(tools.wait(pending, "loadUnpacked", timeout=60))
            if load_error:
                raise RuntimeError(f"Load unpacked: {load_error}")
        result["developer_mode"] = tools.evaluate(
            "chrome.developerPrivate.getProfileConfiguration().then(c => c.inDeveloperMode)")
        result["extension"] = extension_info(tools)
        found = found and bool(result["extension"]) and result["extension"]["state"] == "ENABLED"
    result["found"] = found

    # Close as a user's exit does, so the profile is written.
    try:
        tools.call("Browser.close")
    except (EOFError, OSError):
        pass
    browser.wait(timeout=30)
    if result.get("relaunched"):  # the copy that answered must be gone too
        deadline = time.time() + 30
        while time.time() < deadline:
            try:
                urllib.request.urlopen(f"http://127.0.0.1:{PORT}/json/version", timeout=1).close()
                time.sleep(0.5)
            except OSError:
                break


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("program")
    parser.add_argument("mode", choices=["add", "find"])
    parser.add_argument("--user-data-dir")
    parser.add_argument("--headless", action="store_true")
    parser.add_argument("--extension", help="an unpacked extension's folder")
    parser.add_argument("--folder-dialog", help="the PowerShell script that fills in the folder dialog")
    args = parser.parse_args()
    if args.extension and args.mode == "add" and not args.folder_dialog:
        parser.error("loading an extension needs --folder-dialog")

    command = [args.program, f"--remote-debugging-port={PORT}", "--no-first-run",
               "--no-default-browser-check"]
    if args.headless:
        command.append("--headless=new")
    if args.user_data_dir:
        command.append(f"--user-data-dir={args.user_data_dir}")
    if os.name != "nt":
        command.append("--password-store=basic")
    command.append("about:blank")
    result = {"program": args.program, "mode": args.mode, "found": False, "bookmarks": [],
              "error": ""}
    started = time.time()
    browser = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        run(args, browser, result)
    except Exception as error:  # reported in the JSON line
        result["found"] = False
        result["error"] = f"{type(error).__name__}: {error}"[:400]
    finally:
        if browser.poll() is None:
            browser.terminate()
            browser.wait(timeout=10)
        result["exit_code"] = browser.returncode
        result["seconds"] = round(time.time() - started, 1)
    print(json.dumps(result, ensure_ascii=False))
    return 0 if result["found"] and not result["error"] else 1


if __name__ == "__main__":
    sys.exit(main())
