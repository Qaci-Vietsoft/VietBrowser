#!/usr/bin/env python3
"""Vietnamese input with real input tools under X11 (establish-chromium-fork,
task 4.5; spec localization, "Vietnamese input in browser fields").

The built browser runs in the build container with the network off, under
Xvfb with the openbox window manager, a D-Bus session and ibus-daemon. The
browser loads IBus's GTK 3 input module (GTK_IM_MODULE=ibus), as on a Linux
desktop. xdotool types real X11 key events into the active window. The
browser is otherwise driven over --remote-debugging-pipe (security_test.py's
client), which adds no switch of its own.

Scenarios:
  ibus-unikey-address-bar   Telex "vieetj nam" through IBus with the Unikey
                            engine (ibus-unikey, default options: the word is
                            a composition until committed) in the address bar,
                            with history whose address starts with the typed
                            letters (#telex-in-the-address-bar-with-matching-history)
  retype-address-bar        the same words from a "backspace and retype" tool:
                            what Unikey and EVKey send on Windows, and
                            ibus-bamboo in its X11 key modes. xdotool sends
                            the letters, Backspace and each changed letter as
                            real key events; the IBus engine is set to plain
                            English (xkb:us::eng), so it passes keys through.
  ibus-unikey-settings-search
                            Telex "tifm kieesm" through IBus Unikey in the
                            settings search field (#composition-in-settings-search)
  ibus-unikey-settings-search-narrow
                            the same in a narrow window (700 px), where
                            settings folds the search field into an icon

The address bar's text is read from the search the browser opens when Enter
is pressed: the default search engine's address carries the typed words
(nothing is sent: every name but the local test sites fails to resolve).
ibus-bamboo is not in Ubuntu 22.04's archive, so it is not installed; its key
modes are what the retype scenario sends.

Usage (host):
  input_test.py --target linux-dev [--scenario NAME ...]
Exit status: 0 if every scenario passed, 1 if any failed, 2 if the test could
not run. Report and screenshots: $VB_CHROMIUM_ROOT/logs/input-<time>/.
"""
from __future__ import annotations

import argparse
import http.server
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
from pathlib import Path

HERE = Path(__file__).resolve().parent
MOUNT = "/chromium"
SCENARIOS = ("ibus-unikey-address-bar", "retype-address-bar",
             "ibus-unikey-settings-search", "ibus-unikey-settings-search-narrow")

# Addresses in history, typed before each address-bar scenario, so that the
# typed letters show a suggestion.
HISTORY = ("vietnamnet.vn",)

# Telex keys typed through IBus Unikey, and the expected words.
TELEX_ADDRESS_BAR = ("vieetj nam", "việt nam")
TELEX_SETTINGS = ("tifm kieesm", "tìm kiếm")

# What a backspace-and-retype tool sends for Telex "vieetj nam" (Unikey's
# output on Windows): letters, then Backspace and the changed letter.
RETYPE_OUTPUT = ["v", "i", "e", "BackSpace", "ê", "BackSpace", "ệ", "t", " ",
                 "n", "a", "m"]

DEEP_HELPERS = r"""
  function deepAll(root, selector, out = []) {
    out.push(...root.querySelectorAll(selector));
    for (const element of root.querySelectorAll('*')) {
      if (element.shadowRoot) {
        deepAll(element.shadowRoot, selector, out);
      }
    }
    return out;
  }
  function searchField() {
    return deepAll(document, 'cr-toolbar-search-field')[0];
  }
  function searchInput() {
    const field = searchField();
    return field && field.getSearchInput && field.getSearchInput();
  }
"""


class TestError(Exception):
    pass


def run(command: list[str], env: dict, timeout: float = 20) -> str:
    result = subprocess.run(command, env=env, capture_output=True, text=True,
                            timeout=timeout)
    if result.returncode != 0:
        raise TestError(f"{' '.join(command)}: exit {result.returncode}: "
                        f"{result.stderr.strip()[:300]}")
    return result.stdout.strip()


class PageServer:
    """Answers every request with a small page: the sites in history."""

    def __init__(self) -> None:
        class Handler(http.server.BaseHTTPRequestHandler):
            def do_GET(self) -> None:  # noqa: N802 (http.server's name)
                body = f"<title>{self.headers.get('Host', '')}</title>ok".encode()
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


class Desktop:
    """Xvfb, openbox, a D-Bus session and ibus-daemon."""

    def __init__(self, work: Path) -> None:
        self.processes: list[subprocess.Popen] = []
        self.display = ":%d" % (60 + os.getpid() % 30)
        self.framebuffer = Path(tempfile.mkdtemp(prefix="vb-input-fb-"))
        home = work / "home"
        for folder in ("config", "cache", "data", "runtime"):
            (home / folder).mkdir(parents=True, exist_ok=True)
        (home / "runtime").chmod(0o700)
        self.env = dict(os.environ, DISPLAY=self.display, HOME=str(home),
                        XDG_CONFIG_HOME=str(home / "config"),
                        XDG_CACHE_HOME=str(home / "cache"),
                        XDG_DATA_HOME=str(home / "data"),
                        XDG_RUNTIME_DIR=str(home / "runtime"),
                        GTK_IM_MODULE="ibus", XMODIFIERS="@im=ibus",
                        LANGUAGE="vi", LANG="en_US.UTF-8")
        self.env.pop("XDG_CURRENT_DESKTOP", None)
        self.start(["Xvfb", self.display, "-screen", "0", "1280x800x24",
                    "-nolisten", "tcp", "-fbdir", str(self.framebuffer)])
        self.wait_for(lambda: Path(f"/tmp/.X11-unix/X{self.display[1:]}").exists(),
                      "Xvfb")
        self.start(["openbox"])
        address = run(["dbus-daemon", "--session", "--fork", "--print-address=1",
                       "--print-pid=1"], self.env).splitlines()
        self.env["DBUS_SESSION_BUS_ADDRESS"] = address[0]
        self.dbus_pid = int(address[1])
        self.start(["ibus-daemon", "--xim", "--replace", "--panel=disable"])
        self.wait_for(lambda: self.ibus_ok(), "ibus-daemon")
        self.env["IBUS_ADDRESS"] = run(["ibus", "address"], self.env)
        self.engines = run(["ibus", "list-engine"], self.env)

    def start(self, command: list[str]) -> None:
        self.processes.append(subprocess.Popen(
            command, env=self.env, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL))

    @staticmethod
    def wait_for(condition, what: str, seconds: float = 20) -> None:
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            if condition():
                return
            time.sleep(0.2)
        raise TestError(f"{what} did not start in {seconds} s")

    def ibus_ok(self) -> bool:
        # "ibus engine" fails until an engine is chosen; listing the engines
        # only needs the daemon.
        return subprocess.run(["ibus", "list-engine"], env=self.env,
                              capture_output=True).returncode == 0

    def set_engine(self, name: str) -> str:
        # ibus also runs setxkbmap, which fails under Xvfb (no keyboard
        # descriptions) and makes "ibus engine NAME" exit 1 although the
        # engine is set. The engine in use is read back instead.
        subprocess.run(["ibus", "engine", name], env=self.env,
                       capture_output=True, timeout=20)
        now = run(["ibus", "engine"], self.env)
        if now != name:
            raise TestError(f"ibus engine is {now!r}, not {name!r}")
        return now

    def xdotool(self, *args: str) -> str:
        return run(["xdotool", *args], self.env)

    def screenshot(self, path: Path) -> None:
        sys.path.insert(0, str(HERE))
        import traffic_test  # noqa: PLC0415

        path.write_bytes(traffic_test.xwd_to_png(
            (self.framebuffer / "Xvfb_screen0").read_bytes()))

    def close(self) -> None:
        for process in reversed(self.processes):
            process.terminate()
            try:
                process.wait(5)
            except subprocess.TimeoutExpired:
                process.kill()
        try:
            os.kill(self.dbus_pid, 15)
        except (AttributeError, ProcessLookupError):
            pass
        shutil.rmtree(self.framebuffer, ignore_errors=True)


class InputTest:
    def __init__(self, binary: Path, out: Path, scenarios: list[str]) -> None:
        sys.path.insert(0, str(HERE))
        import security_test as st  # noqa: PLC0415

        self.st = st
        self.out = out
        self.scenarios = scenarios
        self.work = Path(tempfile.mkdtemp(prefix="vb-input-"))
        self.desktop = Desktop(self.work)
        self.pages = PageServer()
        profile = self.work / "profile"
        profile.mkdir()
        maps = ", ".join(f"MAP {host} 127.0.0.1:{self.pages.port}" for host in HISTORY)
        args = [
            f"--user-data-dir={profile}", "--no-first-run",
            "--no-default-browser-check", "--password-store=basic",
            "--ozone-platform=x11", "--window-position=0,0",
            "--window-size=1200,760",
            # The history sites go to the page server over plain HTTP; every
            # other name fails to resolve, so nothing leaves the machine.
            f"--host-resolver-rules={maps}, MAP * ~NOTFOUND, EXCLUDE 127.0.0.1",
            # The history sites are served over HTTP only: no HTTPS attempt
            # and no HTTPS-first warning before them.
            "--disable-features=HttpsUpgrades,HttpsFirstBalancedModeAutoEnable",
            "about:blank",
        ]
        self.browser = st.Browser(binary, args, self.desktop.env,
                                  out / "browser.log")
        self.report: dict = {"display": self.desktop.display,
                             "ibus_engines": self.desktop.engines.splitlines(),
                             "browser_args": args, "scenarios": {}}

    # --- browser helpers -------------------------------------------------------

    def page_session(self) -> tuple[str, str]:
        """The first tab's target and a session attached to it."""
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            targets = self.browser.send("Target.getTargets")["targetInfos"]
            pages = [t for t in targets if t["type"] == "page"]
            if pages:
                target = pages[0]["targetId"]
                session = self.browser.send(
                    "Target.attachToTarget",
                    {"targetId": target, "flatten": True})["sessionId"]
                return target, session
            time.sleep(0.2)
        raise TestError("no tab")

    def url_of(self, target: str) -> str:
        for info in self.browser.send("Target.getTargets")["targetInfos"]:
            if info["targetId"] == target:
                return info["url"]
        return ""

    def navigate_typed(self, session: str, url: str) -> None:
        self.browser.send("Page.navigate", {"url": url, "transitionType": "typed"},
                          session)
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            try:
                state = self.browser.evaluate(
                    session, "[document.readyState, location.href]")
            except self.st.TestFailure:
                state = None
            if state and state[0] == "complete" and state[1].startswith(url):
                return
            time.sleep(0.2)
        raise TestError(f"{url} did not load")

    def window(self) -> str:
        pid = str(self.browser.process.pid)
        # xdotool walks the window tree; a window closed during the walk (a
        # popup, a tooltip) makes it fail with BadWindow. Try again.
        for attempt in range(5):
            try:
                return self.desktop.xdotool("search", "--sync", "--onlyvisible",
                                            "--pid", pid).splitlines()[0]
            except TestError:
                if attempt == 4:
                    raise
                time.sleep(0.5)
        raise AssertionError("unreachable")

    def activate(self) -> None:
        self.desktop.xdotool("windowactivate", "--sync", self.window())
        time.sleep(0.5)

    def type_keys(self, steps: list[str]) -> None:
        """Types each step as real key events: a key name (BackSpace,
        Return, ...) or text."""
        for step in steps:
            if step in ("BackSpace", "Return", "Delete", "space"):
                self.desktop.xdotool("key", "--clearmodifiers", step)
            else:
                self.desktop.xdotool("type", "--delay", "60", step)
            time.sleep(0.05)

    def search_words(self, target: str, before: str) -> tuple[list[str], str]:
        """The query values of the search the tab opened."""
        deadline = time.monotonic() + 15
        url = ""
        while time.monotonic() < deadline:
            url = self.url_of(target)
            if url != before and "?" in url:
                break
            time.sleep(0.2)
        query = urllib.parse.urlsplit(url).query
        return [value for _, value in urllib.parse.parse_qsl(query)], url

    # --- scenarios ---------------------------------------------------------------

    def address_bar(self, name: str, engine: str, steps: list[str],
                    expected: str) -> dict:
        started = time.monotonic()
        target, session = self.page_session()
        for host in HISTORY:   # typed twice, so it is suggested inline
            for _ in range(2):
                self.navigate_typed(session, f"http://{host}/")
        engine_now = self.desktop.set_engine(engine)
        self.activate()
        before = self.url_of(target)
        self.desktop.xdotool("key", "--clearmodifiers", "ctrl+l")
        time.sleep(0.3)
        self.type_keys(steps)
        time.sleep(0.5)
        self.desktop.screenshot(self.out / f"{name}-typed.png")
        self.type_keys(["Return"])
        values, url = self.search_words(target, before)
        passed = expected in values
        return {"engine": engine_now, "typed": steps, "expected": expected,
                "search_url": url, "query_values": values, "passed": passed,
                "seconds": round(time.monotonic() - started, 1)}

    def settings_search(self, name: str, narrow: bool = False) -> dict:
        started = time.monotonic()
        target, session = self.page_session()
        if narrow:
            self.desktop.xdotool("windowsize", "--sync", self.window(), "700", "760")
        self.browser.send("Page.navigate", {"url": "chrome://settings"}, session)
        focused = False
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline and not focused:
            try:
                focused = self.browser.evaluate(session, DEEP_HELPERS + """
                  (() => { const input = searchInput();
                           if (!input) return false;
                           searchField().showAndFocus(); return true; })()""")
            except self.st.TestFailure:
                focused = False
            time.sleep(0.3)
        if not focused:
            raise TestError("settings search field not found")
        engine_now = self.desktop.set_engine("Unikey")
        self.activate()
        self.browser.evaluate(session, DEEP_HELPERS + "searchField().showAndFocus()")
        time.sleep(0.3)
        keys, expected = TELEX_SETTINGS
        self.type_keys([keys])
        time.sleep(1.5)
        state = {}
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            state = self.browser.evaluate(session, DEEP_HELPERS + """
              (() => {
                const hits = deepAll(document, '.search-highlight-hit')
                                 .filter(hit => hit.checkVisibility());
                const noResults = deepAll(document, '#noSearchResults')[0];
                return {value: searchInput().value, hits: hits.length,
                        narrow: searchField().narrow,
                        first: hits.length ? hits[0].textContent : '',
                        noResultsShown: !!noResults && noResults.checkVisibility()};
              })()""") or {}
            if state.get("hits"):
                break
            time.sleep(0.3)
        self.desktop.screenshot(self.out / f"{name}.png")
        passed = (state.get("value", "").strip() == expected and state.get("hits", 0) > 0
                  and not state.get("noResultsShown"))
        return {"engine": engine_now, "typed": keys, "expected": expected,
                "field": state, "passed": passed,
                "seconds": round(time.monotonic() - started, 1)}

    def run(self) -> None:
        for name in self.scenarios:
            try:
                if name == "ibus-unikey-address-bar":
                    keys, expected = TELEX_ADDRESS_BAR
                    result = self.address_bar(name, "Unikey", [keys], expected)
                elif name == "retype-address-bar":
                    result = self.address_bar(name, "xkb:us::eng", RETYPE_OUTPUT,
                                              TELEX_ADDRESS_BAR[1])
                else:
                    result = self.settings_search(name, narrow=name.endswith("-narrow"))
            except (TestError, self.st.TestFailure, subprocess.TimeoutExpired) as error:
                result = {"passed": False, "error": str(error)}
            self.report["scenarios"][name] = result
            print(f"{'PASS' if result['passed'] else 'FAIL'}  {name}: "
                  f"{json.dumps(result, ensure_ascii=False)}", flush=True)

    def close(self) -> None:
        self.browser.close()
        self.desktop.close()
        shutil.rmtree(self.work, ignore_errors=True)


def inside(args: argparse.Namespace) -> int:
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    binary = Path(MOUNT) / "src" / "out" / args.target / "vietbrowser"
    started = time.monotonic()
    test = None
    try:
        test = InputTest(binary, out, args.scenario or list(SCENARIOS))
        test.run()
        report = test.report
    except TestError as error:
        report = {"error": str(error), "scenarios": {}}
    finally:
        if test:
            test.close()
    report["seconds"] = round(time.monotonic() - started, 1)
    report["passed"] = bool(report["scenarios"]) and all(
        result["passed"] for result in report["scenarios"].values())
    (out / "report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2))
    if "error" in report:
        print(f"input_test.py: {report['error']}", file=sys.stderr)
        return 2
    return 0 if report["passed"] else 1


def host(args: argparse.Namespace) -> int:
    root = os.environ.get("VB_CHROMIUM_ROOT")
    if not root:
        print("input_test.py: VB_CHROMIUM_ROOT is not set", file=sys.stderr)
        return 2
    stamp = time.strftime("%Y%m%d-%H%M%S")
    command = [sys.executable, str(HERE / "build_env.py"), "run", "--network", "none",
               "--browser-sandbox", "--", "python3", str(HERE / "input_test.py"),
               "--inside", "--target", args.target,
               "--out", f"{MOUNT}/logs/input-{stamp}"]
    for name in args.scenario:
        command += ["--scenario", name]
    started = time.monotonic()
    code = subprocess.run(command).returncode
    report_path = Path(root) / "logs" / f"input-{stamp}" / "report.json"
    print(f"input_test.py: exit {code}, report {report_path} "
          f"({time.monotonic() - started:.0f} s)")
    return code


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--target", default="linux-dev")
    parser.add_argument("--scenario", action="append", choices=SCENARIOS, default=[])
    parser.add_argument("--inside", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--out", help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    return inside(args) if args.inside else host(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
