#!/usr/bin/env python3
"""Scam protection in a built VietBrowser, against a local test list server
(add-scam-and-login-protection, tasks 4.2 and 4.3, design D2).

Starts the security server of services/security-server in test mode, with
synthetic test lists, and a page server for made-up *.test sites. Then starts
the built browser with a new, temporary profile, pointed at that server with
--vietbrowser-safe-browsing-url (accepted by development builds only), and
drives it over the DevTools protocol on a pipe (--remote-debugging-pipe).
ChromeDriver is not used: it adds --disable-background-networking, which
turns off Safe Browsing's list updates.

Every result is against a local test server with synthetic lists, so the
report labels them "mock". They show that Chromium's client, as patched,
works with VietBrowser's server and sends what the spec allows; they say
nothing about any real threat feed's coverage.

Scenarios, each timed (spec phishing-protection):
  update          the first list update reaches the test server; records the
                  lists the client asks for (design D2's [A] on the exact list
                  set) and that no API key is sent.
  scam-page-en    warning-before-a-known-dangerous-site#listed-scam-page: a
                  listed page shows Chromium's Safe Browsing warning, English.
  not-listed      #address-not-on-any-list: an unlisted page opens normally.
  hash-prefix     checks-reveal-no-visited-address#page-whose-hash-prefix-
                  matches: a page whose 4-byte hash prefix is on a list, but
                  whose full hash is not, makes one full-hash request carrying
                  4-byte prefixes only, and opens normally.
  download        #download-from-a-listed-malware-address: a download from a
                  listed address is marked dangerous in chrome://downloads.
  fifty-pages     #browsing-pages-on-no-list: 50 pages on no list make no
                  full-hash request, and no request carries any address.
  regular-update  lists-kept-current#regular-update: with the server's
                  minimum wait at 60 seconds (the client's floor), an address
                  listed after the first update is warned about after the
                  next one, and no two consecutive updates are further apart
                  than that wait plus a margin.
  server-unreachable
                  lists-kept-current#server-unreachable-for-a-day: the
                  browser's record of its last list update (Local State,
                  patch 0028) matches the server's log; set back by 25 hours,
                  with the browser started again on the same profile and the
                  server answering every request with 503, the security
                  settings say that phishing protection is out of date and
                  give that time; the on-device lists are still consulted (a
                  listed page makes a full-hash request); a failed update
                  records nothing. Whether the listed page is warned is
                  reported, not checked: Chromium needs a full-hash answer
                  to warn (see fork-decisions).
  scam-page-vi    #listed-scam-page in Vietnamese: a second browser with a
                  Vietnamese interface (LANGUAGE=vi; Linux ignores --lang).

  security_test.py --target linux-dev [--skip SCENARIO ...] [--keep]
  security_test.py --browser PATH

Linux only for now (headless Ozone platform; the browser's sandbox stays on).
Exit status: 0 when every check passes, 1 when a check fails, 2 when the test
could not run. Prints a JSON report; the temporary folder (profiles, logs) is
kept when a check fails or with --keep.
"""

from __future__ import annotations

import argparse
import base64
import datetime
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "services" / "security-server"))
from vbsecurity import proto, urlhash  # noqa: E402
from vbsecurity.server import Service, decode_request_param, serve_in_thread  # noqa: E402

LABEL = "mock: local test list server with synthetic lists (Linux)"
FIRST_UPDATE_SECONDS = 60      # --safebrowsing-fast-initial-lists-update: 10 to 20 s
SCENARIOS = ("update", "scam-page-en", "not-listed", "hash-prefix", "download",
             "fifty-pages", "regular-update", "warning-links", "report-a-mistake",
             "server-unreachable", "scam-page-vi", "vietnamese-strings")
MINIMUM_WAIT_SECONDS = 60      # the test server's; the client's floor
UPDATE_GAP_MARGIN_SECONDS = 30
# Local State: when a list update last completed (patch 0028), as Chromium
# stores a time: microseconds since 1601-01-01, as a string.
LAST_UPDATE_PREF = ("vietbrowser", "safe_browsing", "lists_last_updated")
WINDOWS_EPOCH_TO_UNIX_SECONDS = 11644473600
SET_BACK_HOURS = 25            # past the settings' 24 hours
# downloads.mojom DangerType, in order.
DANGER_TYPES = ["kNoApplicableDangerType", "kDangerousFile", "kDangerousUrl",
                "kDangerousContent", "kCookieTheft", "kUncommonContent",
                "kDangerousHost", "kPotentiallyUnwanted"]
# downloads.mojom State, in order.
DOWNLOAD_STATES = ["kInProgress", "kCancelled", "kComplete", "kPaused",
                   "kDangerous", "kInterrupted", "kInsecure"]

START_URL = "http://ok.test/trang-chu"    # on no list; opened before a listed one
SCAM_URL = "http://scam.test/dang-nhap"
LATER_URL = "http://later.test/"
COLLIDE_URL = "http://collide.test/"
DOWNLOAD_URL = "http://files.test/cai-dat.exe"
MALWARE_URL = "http://malware.test/"
UNWANTED_URL = "http://unwanted.test/"
# The kinds of Safe Browsing warning page, each with a listed test address.
WARNING_KINDS = (("phishing", SCAM_URL), ("malware", MALWARE_URL),
                 ("harmful", UNWANTED_URL))
# Strings of a warning page that are not text to translate.
NOT_TEXT = {"type", "language", "textdirection", "fontfamily", "fontsize",
            "url", "privacyurl", "is_giant", "overridable", "hide_primary_button",
            "fontfamilyMd"}

# The links of a warning page, its visible text and its strings.
LINKS_JS = """(() => ({
  links: [...document.querySelectorAll('a')].map(a => ({
      id: a.id, href: a.getAttribute('href') || '', text: a.innerText.trim(),
      visible: a.getClientRects().length > 0 &&
               getComputedStyle(a).visibility !== 'hidden'})),
  text: document.body ? document.body.innerText : '',
  strings: window.loadTimeDataRaw || {},
}))()"""

# What the page reports about itself. An interstitial (committed as an error
# page, chrome-error://chromewebdata/) gets its strings from C++ as
# window.loadTimeDataRaw, including its "type" (SAFEBROWSING, LOOKALIKE, ...).
PAGE_STATE_JS = """(() => {
  const raw = window.loadTimeDataRaw || {};
  return {
    old: !!window.__vbOld,
    url: location.href,
    ready: document.readyState,
    title: document.title,
    lang: raw.language || document.documentElement.lang,
    type: raw.type || null,
    heading: raw.heading || null,
  };
})()"""

DOWNLOADS_JS = """(() => {
  const m = document.querySelector('downloads-manager');
  if (!m || !m.items_) return null;
  return m.items_.map(i => ({url: (i.url && i.url.url) || i.url,
                            dangerType: i.dangerType, state: i.state}));
})()"""


class TestFailure(Exception):
    pass


def request_text(entry: dict) -> str:
    """A logged list-server request as text: its fields and its decoded bytes."""
    fields = {k: v for k, v in entry.items() if k not in ("raw", "time")}
    raw = base64.b64decode(entry.get("raw", "")).decode("latin-1")
    return json.dumps(fields) + raw


# --- Page server for the *.test sites ------------------------------------------

class PageServer:
    """Serves a small page for any host and path, and an .exe as a download."""

    def __init__(self) -> None:
        self.requests: list[str] = []
        server = self

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self) -> None:  # noqa: N802 (http.server's name)
                host = (self.headers.get("Host") or "").split(":")[0]
                server.requests.append(f"{host}{self.path}")
                if self.path.endswith(".exe"):
                    body = b"MZ" + b"\0" * 510   # not a real program
                    self.send_response(200)
                    self.send_header("Content-Type", "application/octet-stream")
                    self.send_header("Content-Disposition",
                                     'attachment; filename="cai-dat.exe"')
                else:
                    body = (f"<!doctype html><title>{host}</title>"
                            f"<p>Test page on {host}</p>").encode()
                    self.send_response(200)
                    self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *args) -> None:
                pass

        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.httpd.daemon_threads = True
        self.port = self.httpd.server_address[1]
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()

    def close(self) -> None:
        self.httpd.shutdown()
        self.httpd.server_close()


class DownServer:
    """The security server out of reach: answers every request with 503
    Service Unavailable, and notes which endpoint was asked, when, and the
    hash prefixes of a full-hash request."""

    def __init__(self) -> None:
        self.requests: list[dict] = []
        server = self

        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def _fail(self) -> None:
                parts = urllib.parse.urlsplit(self.path)
                length = int(self.headers.get("Content-Length") or 0)
                body = self.rfile.read(length) if length > 0 else b""
                entry = {"path": parts.path, "time": time.time()}
                if parts.path == "/v4/fullHashes:find":
                    request = proto.parse_full_hash_request(
                        decode_request_param(parts.query, body))
                    entry["prefixes"] = [p.hex() for p in request.prefixes]
                server.requests.append(entry)
                self.send_response(503)
                self.send_header("Content-Length", "0")
                self.end_headers()

            do_GET = _fail    # noqa: N815 (http.server's names)
            do_POST = _fail   # noqa: N815

            def log_message(self, *args) -> None:
                pass

        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.httpd.daemon_threads = True
        self.port = self.httpd.server_address[1]
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()

    def asked(self, path: str) -> list[dict]:
        return [r for r in self.requests if r["path"] == path]

    def close(self) -> None:
        self.httpd.shutdown()
        self.httpd.server_close()


def read_last_update(profile: Path) -> float | None:
    """The browser's record of its last completed list update, as a Unix
    time, from the profile's Local State; None when there is none."""
    try:
        state = json.loads((profile / "Local State").read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    value = state
    for key in LAST_UPDATE_PREF:
        value = value.get(key) if isinstance(value, dict) else None
    if not value or int(value) == 0:
        return None
    return int(value) / 1e6 - WINDOWS_EPOCH_TO_UNIX_SECONDS


def write_last_update(profile: Path, unix_time: float) -> None:
    path = profile / "Local State"
    state = json.loads(path.read_text(encoding="utf-8"))
    node = state
    for key in LAST_UPDATE_PREF[:-1]:
        node = node.setdefault(key, {})
    node[LAST_UPDATE_PREF[-1]] = str(
        int(round((unix_time + WINDOWS_EPOCH_TO_UNIX_SECONDS) * 1e6)))
    path.write_text(json.dumps(state), encoding="utf-8")


def server_time(entry: dict) -> float:
    """A logged list-server request's time (ISO 8601, UTC) as a Unix time."""
    return datetime.datetime.fromisoformat(entry["time"]).timestamp()


# The security settings' "out of date" row (patch 0028), inside the settings
# page's shadow roots; null until the page has drawn it.
OUT_OF_DATE_JS = """(() => {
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
  const ready = deepFind(document, '#safeBrowsingRadioGroup');
  if (!ready) return null;
  const row = deepFind(document, '#vietbrowserPhishingListsOutOfDate');
  return {shown: !!row && row.checkVisibility(),
          text: row ? row.innerText.trim() : null};
})()"""


# --- DevTools protocol over a pipe ---------------------------------------------

class Browser:
    """The browser, driven over --remote-debugging-pipe (fd 3 in, fd 4 out,
    messages separated by NUL bytes)."""

    def __init__(self, binary: Path, args: list[str], env: dict[str, str],
                 log: Path) -> None:
        to_browser_r, self._to_browser = os.pipe()
        self._from_browser, from_browser_w = os.pipe()

        def child_fds() -> None:
            os.dup2(to_browser_r, 3)
            os.dup2(from_browser_w, 4)

        self.log = log.open("wb")
        self.process = subprocess.Popen(
            [str(binary), "--remote-debugging-pipe", *args], env=env,
            stdin=subprocess.DEVNULL, stdout=self.log, stderr=subprocess.STDOUT,
            preexec_fn=child_fds, pass_fds=(3, 4))
        os.close(to_browser_r)
        os.close(from_browser_w)
        self._next_id = 0
        self._results: dict[int, dict] = {}
        # Protocol events (messages without an id), in arrival order, for
        # checks that need them (page_style_check.py).
        self.events: list[dict] = []
        self._lock = threading.Condition()
        self._closed = False
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self) -> None:
        buffer = b""
        while True:
            try:
                chunk = os.read(self._from_browser, 65536)
            except OSError:
                chunk = b""
            if not chunk:
                break
            buffer += chunk
            while b"\0" in buffer:
                message, buffer = buffer.split(b"\0", 1)
                data = json.loads(message)
                if "id" in data:
                    with self._lock:
                        self._results[data["id"]] = data
                        self._lock.notify_all()
                else:
                    with self._lock:
                        self.events.append(data)
        with self._lock:
            self._closed = True
            self._lock.notify_all()

    def send(self, method: str, params: dict | None = None,
             session: str | None = None, timeout: float = 30) -> dict:
        with self._lock:
            self._next_id += 1
            message_id = self._next_id
        message = {"id": message_id, "method": method, "params": params or {}}
        if session:
            message["sessionId"] = session
        try:
            os.write(self._to_browser, json.dumps(message).encode() + b"\0")
        except OSError as error:
            raise TestFailure(f"{method}: browser pipe closed ({error})") from error
        deadline = time.monotonic() + timeout
        with self._lock:
            while message_id not in self._results:
                remaining = deadline - time.monotonic()
                if self._closed or remaining <= 0:
                    raise TestFailure(f"no answer to {method} "
                                      f"({'browser closed' if self._closed else 'timeout'})")
                self._lock.wait(remaining)
            result = self._results.pop(message_id)
        if "error" in result:
            raise TestFailure(f"{method}: {result['error'].get('message')}")
        return result.get("result", {})

    def new_tab(self) -> str:
        target = self.send("Target.createTarget", {"url": "about:blank"})["targetId"]
        return self.send("Target.attachToTarget",
                         {"targetId": target, "flatten": True})["sessionId"]

    def evaluate(self, session: str, expression: str):
        result = self.send("Runtime.evaluate", {"expression": expression,
                                                "returnByValue": True}, session)
        return result.get("result", {}).get("value")

    def open(self, session: str, url: str, seconds: float = 20) -> dict:
        """Navigates and returns the page state once the new page has loaded."""
        try:   # mark the current document, so that it is not taken for the new one
            self.evaluate(session, "window.__vbOld = true")
        except TestFailure:
            pass
        self.send("Page.navigate", {"url": url}, session)
        deadline = time.monotonic() + seconds
        state: dict = {}
        while time.monotonic() < deadline:
            try:
                state = self.evaluate(session, PAGE_STATE_JS) or {}
            except TestFailure:
                state = {}   # the page is between documents
            if state.get("ready") == "complete" and not state.get("old") and (
                    state.get("type") or state.get("url", "").startswith(url.rstrip("/"))):
                return state
            time.sleep(0.2)
        raise TestFailure(f"{url} did not load in {seconds} s (last state {state})")

    def close(self) -> None:
        if self.log.closed:
            return
        try:
            self.send("Browser.close", timeout=10)
        except TestFailure:
            pass
        try:
            self.process.wait(20)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
        for fd in (self._to_browser, self._from_browser):
            try:
                os.close(fd)
            except OSError:
                pass
        self.log.close()


# --- The test -------------------------------------------------------------------

class SecurityTest:
    def __init__(self, binary: Path, work: Path, skip: set[str]) -> None:
        self.binary = binary
        self.work = work
        self.skip = skip
        self.checks: list[dict] = []
        self.steps: list[dict] = []
        self.service = Service(test_mode=True,
                               minimum_wait_seconds=MINIMUM_WAIT_SECONDS)
        self.list_server, _ = serve_in_thread(self.service)
        self.sb_port = self.list_server.server_address[1]
        self.pages = PageServer()
        self.collide_fake = b""
        # Each warning page's strings, by language and kind.
        self.page_strings: dict[str, dict[str, dict]] = {}

    # Checks and steps -----------------------------------------------------------

    def check(self, scenario: str, name: str, ok: bool, detail="") -> None:
        self.checks.append({"scenario": scenario, "check": name, "ok": bool(ok),
                            "detail": detail})

    def step(self, name: str, action) -> None:
        if name in self.skip:
            self.steps.append({"step": name, "status": "skipped (--skip)",
                               "seconds": 0})
            return
        start = time.monotonic()
        entry = {"step": name}
        try:
            entry["detail"] = action()
            entry["status"] = "done"
        except TestFailure as error:
            entry["status"] = "failed"
            self.check(name, "ran", False, str(error))
        entry["seconds"] = round(time.monotonic() - start, 1)
        self.steps.append(entry)

    # Lists ----------------------------------------------------------------------

    def seed_lists(self) -> None:
        """Synthetic lists, in place before the browser's first update."""
        self.service.add_urls("SOCIAL_ENGINEERING", "URL", [SCAM_URL], "site", "test")
        self.service.add_urls("MALICIOUS_BINARY", "URL", [DOWNLOAD_URL], "site", "test")
        self.service.add_urls("MALWARE_THREAT", "URL", [MALWARE_URL], "site", "test")
        self.service.add_urls("UNWANTED_SOFTWARE", "URL", [UNWANTED_URL], "site", "test")
        # A full hash that shares collide.test's 4-byte prefix and nothing else.
        real = urlhash.full_hash(urlhash.site_expression(COLLIDE_URL))
        self.collide_fake = real[:4] + bytes(b ^ 0xFF for b in real[4:])
        self.service.lists.add(proto.THREAT_TYPES["SOCIAL_ENGINEERING"],
                               proto.ENTRY_TYPES["URL"], [self.collide_fake], "test")

    def requests(self, endpoint: str) -> list[dict]:
        return [r for r in self.service.requests() if r.get("endpoint") == endpoint]

    def wait_for(self, what: str, condition, seconds: float):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            value = condition()
            if value:
                return value
            time.sleep(0.5)
        raise TestFailure(f"{what}: not within {seconds} s")

    # Browser --------------------------------------------------------------------

    def start_browser(self, name: str, language: str,
                      safe_browsing_url: str | None = None) -> Browser:
        """A browser on profile `name`: a new one, or the one an earlier
        browser of that name left."""
        home = self.work / name / "home"
        profile = self.work / name / "profile"
        downloads = self.work / name / "downloads"
        for folder in (home, profile / "Default", downloads):
            folder.mkdir(parents=True, exist_ok=True)
        preferences = profile / "Default" / "Preferences"
        if not preferences.exists():
            preferences.write_text(json.dumps({
                "download": {"default_directory": str(downloads),
                             "prompt_for_download": False}}))
        env = dict(os.environ)
        env.update(HOME=str(home), XDG_CONFIG_HOME=str(home / "config"),
                   XDG_CACHE_HOME=str(home / "cache"), XDG_DATA_HOME=str(home / "data"),
                   LANGUAGE=language)
        args = [
            f"--user-data-dir={profile}", "--no-first-run",
            "--no-default-browser-check", "--password-store=basic",
            "--ozone-platform=headless",
            "--vietbrowser-safe-browsing-url="
            + (safe_browsing_url or f"http://127.0.0.1:{self.sb_port}/v4"),
            "--safebrowsing-fast-initial-lists-update",
            # The made-up sites go to the page server; every other name fails
            # to resolve, so the run stays on this machine.
            f"--host-resolver-rules=MAP *.test 127.0.0.1:{self.pages.port}, "
            "MAP * ~NOTFOUND, EXCLUDE 127.0.0.1",
            "about:blank",
        ]
        return Browser(self.binary, args, env, self.work / name / "browser.log")

    def wait_first_update(self, after: int) -> dict:
        return self.wait_for(
            "first list update",
            lambda: (self.requests("update")[after:] or [None])[0],
            FIRST_UPDATE_SECONDS)

    def open_until_warned(self, browser: Browser, tab: str, url: str,
                          tries: int = 8) -> tuple[dict, int]:
        """The lists are written to disk just after an update arrives, so the
        first navigation may come too early; tries again a few times."""
        state: dict = {}
        for attempt in range(1, tries + 1):
            # From a page on no list, so that leaving the warning has somewhere
            # to go back to, even after an attempt that was not warned.
            browser.open(tab, START_URL)
            state = browser.open(tab, url)
            if state.get("type"):
                return state, attempt
            time.sleep(1.5)
        return state, tries

    def leave_by_main_button(self, browser: Browser, tab: str,
                             seconds: float = 15) -> dict:
        """Clicks the warning's main button and returns the state of the page
        the tab is on afterwards."""
        browser.evaluate(tab, "document.querySelector('#primary-button').click()")
        deadline = time.monotonic() + seconds
        state: dict = {}
        while time.monotonic() < deadline:
            try:
                state = browser.evaluate(tab, PAGE_STATE_JS) or {}
            except TestFailure:
                state = {}   # the page is between documents
            if (state.get("ready") == "complete" and not state.get("type")
                    and not state.get("url", "").startswith("chrome-error:")):
                return state
            time.sleep(0.2)
        return state

    def follow_link(self, browser: Browser, tab: str, listed_url: str,
                    link_id: str) -> dict:
        """Shows the warning for `listed_url`, clicks one of its links, and
        returns where it led: a new tab or the same one, and the address."""
        state, _ = self.open_until_warned(browser, tab, listed_url)
        if not state.get("type"):
            raise TestFailure(f"no warning for {listed_url}: {state}")
        before = {t["targetId"] for t in browser.send("Target.getTargets")["targetInfos"]
                  if t["type"] == "page"}
        browser.evaluate(tab, f"document.getElementById('{link_id}').click()")
        deadline = time.monotonic() + 5   # a page here opens well within 1 s
        while time.monotonic() < deadline:
            new = [t for t in browser.send("Target.getTargets")["targetInfos"]
                   if t["type"] == "page" and t["targetId"] not in before and t["url"]
                   and t["url"] != "about:blank"]
            if new:
                for target in new:
                    browser.send("Target.closeTarget", {"targetId": target["targetId"]})
                return {"opened_in": "new tab", "url": new[0]["url"]}
            try:
                url = browser.evaluate(tab, "location.href") or ""
            except TestFailure:
                url = ""
            if url and not url.startswith("chrome-error:"):
                return {"opened_in": "same tab", "url": url}
            time.sleep(0.2)
        return {"opened_in": None, "url": None}

    def collect_strings(self, browser: Browser, tab: str, language: str) -> None:
        for kind, url in WARNING_KINDS:
            state, _ = self.open_until_warned(browser, tab, url)
            if state.get("type"):
                page = browser.evaluate(tab, LINKS_JS) or {}
                self.page_strings.setdefault(language, {})[kind] = page.get("strings", {})

    # Scenarios -----------------------------------------------------------------

    def update_scenario(self) -> dict:
        update = self.wait_first_update(0)
        lists = sorted({(l["threat_type"], l["platform_type"], l["threat_entry_type"])
                        for l in update["lists"]})
        names = {v: k for k, v in proto.THREAT_TYPES.items()}
        platforms = {v: k for k, v in proto.PLATFORM_TYPES.items()}
        entries = {v: k for k, v in proto.ENTRY_TYPES.items()}
        readable = [f"{names.get(t, t)}/{platforms.get(p, p)}/{entries.get(e, e)}"
                    for t, p, e in lists]
        self.check("update", "first update reached the test server", True,
                   f"after {update['time']}")
        self.check("update", "client asks for the social engineering list",
                   any(t == 5 for t, _, _ in lists), readable)
        self.check("update", "client asks for the download (malicious binary) list",
                   any(t == 7 for t, _, _ in lists), readable)
        self.check("update", "no API key in the request",
                   "key" not in update.get("query_params", []), update.get("query_params"))
        return {"lists_requested": readable, "query_params": update.get("query_params"),
                "client": update.get("client")}

    # covers: phishing-protection/warning-before-a-known-dangerous-site#listed-scam-page
    def scam_page_scenario(self, browser: Browser, tab: str, name: str) -> dict:
        state, attempts = self.open_until_warned(browser, tab, SCAM_URL)
        self.check(name, "listed page shows the Safe Browsing warning",
                   state.get("type") == "SAFEBROWSING", state)
        left = self.leave_by_main_button(browser, tab)
        self.check(name, "the warning's main button leaves the site",
                   left.get("url", "").startswith(START_URL) and not left.get("type"),
                   left)
        return {"page": state, "attempts": attempts, "after_main_button": left}

    # covers: phishing-protection/warning-before-a-known-dangerous-site#address-not-on-any-list
    def not_listed_scenario(self, browser: Browser, tab: str) -> dict:
        before = len(self.requests("full_hash"))
        state = browser.open(tab, START_URL)
        self.check("not-listed", "unlisted page opens with no warning",
                   state.get("type") is None and state.get("title") == "ok.test", state)
        self.check("not-listed", "no network lookup for it",
                   len(self.requests("full_hash")) == before,
                   len(self.requests("full_hash")) - before)
        return {"page": state}

    # covers: phishing-protection/checks-reveal-no-visited-address#page-whose-hash-prefix-matches
    def hash_prefix_scenario(self, browser: Browser, tab: str) -> dict:
        before = len(self.requests("full_hash"))
        state = browser.open(tab, COLLIDE_URL)
        new = self.wait_for("full-hash request",
                            lambda: self.requests("full_hash")[before:], 15)
        prefix = self.collide_fake[:4].hex()
        sizes = sorted({s for r in new for s in r["prefix_sizes"]})
        self.check("hash-prefix", "page opens with no warning (full hash differs)",
                   state.get("type") is None, state)
        self.check("hash-prefix", "the full-hash request carries the matching prefix",
                   any(prefix in r["prefixes"] for r in new), [r["prefixes"] for r in new])
        self.check("hash-prefix", "every prefix sent is 4 bytes or shorter",
                   sizes and max(sizes) <= 4, sizes)
        self.check("hash-prefix", "no address in the full-hash request",
                   all(not r["urls"] for r in new)
                   and not any("collide" in request_text(r) for r in new))
        return {"requests": len(new), "prefixes": [r["prefixes"] for r in new],
                "prefix_sizes": sizes}

    # covers: phishing-protection/warning-before-a-known-dangerous-site#download-from-a-listed-malware-address
    def download_scenario(self, browser: Browser, tab: str) -> dict:
        browser.send("Page.navigate", {"url": DOWNLOAD_URL}, tab)
        downloads_tab = browser.new_tab()
        items = None
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            browser.open(downloads_tab, "chrome://downloads/")
            items = browser.evaluate(downloads_tab, DOWNLOADS_JS)
            if items and items[0].get("dangerType") not in (None, 0):
                break
            time.sleep(1)
        item = (items or [{}])[0]
        danger = item.get("dangerType")
        danger_name = (DANGER_TYPES[danger] if isinstance(danger, int)
                       and danger < len(DANGER_TYPES) else danger)
        state = item.get("state")
        state_name = (DOWNLOAD_STATES[state] if isinstance(state, int)
                      and state < len(DOWNLOAD_STATES) else state)
        self.check("download", "download from a listed address is marked dangerous",
                   danger_name == "kDangerousUrl", item)
        self.check("download", "the download is held, not completed",
                   state_name == "kDangerous", state_name)
        return {"item": item, "danger_type": danger_name, "state": state_name}

    # covers: phishing-protection/checks-reveal-no-visited-address#browsing-pages-on-no-list
    def fifty_pages_scenario(self, browser: Browser, tab: str) -> dict:
        before_full = len(self.requests("full_hash"))
        before_all = len(self.service.requests())
        start = time.monotonic()
        for i in range(50):
            state = browser.open(tab, f"http://site{i}.test/page{i}?q=secret{i}")
            if state.get("type"):
                raise TestFailure(f"page {i} warned: {state}")
        seconds = round(time.monotonic() - start, 1)
        time.sleep(2)
        new = self.service.requests()[before_all:]
        carried = [r for r in new if any(
            word in request_text(r) for word in ("site", "page", "secret", ".test"))]
        self.check("fifty-pages", "no full-hash request for 50 pages on no list",
                   len(self.requests("full_hash")) == before_full,
                   len(self.requests("full_hash")) - before_full)
        self.check("fifty-pages", "no request to the list server carries an address",
                   not carried, carried[:3])
        return {"pages": 50, "browsing_seconds": seconds,
                "list_server_requests_meanwhile": [r.get("endpoint") for r in new]}

    # covers: phishing-protection/warning-pages-link-to-vietbrowser-and-the-data-provider#links-on-the-warning-page
    def warning_links_scenario(self, browser: Browser, tab: str) -> dict:
        """Lists every link of each kind of warning page, with its Details
        open, and follows each one (hidden ones too, by script), except the
        link that opens the site anyway: following it lets the site through
        for the rest of the session."""
        server = f"http://127.0.0.1:{self.sb_port}/"

        def where(address: str, listed_url: str) -> str:
            if address.startswith(server):
                return "VietBrowser's server"
            if address.startswith("chrome://"):
                return "a page of the browser"
            if address.rstrip("/") == listed_url.rstrip("/"):
                return "the blocked site"
            return "elsewhere"

        result = {}
        for kind, url in WARNING_KINDS:
            state, _ = self.open_until_warned(browser, tab, url)
            self.check("warning-links", f"{kind}: warning shown",
                       state.get("type") == "SAFEBROWSING", state)
            browser.evaluate(tab, "document.getElementById('details-button').click()")
            time.sleep(0.3)
            page = browser.evaluate(tab, LINKS_JS) or {}
            self.page_strings.setdefault("en", {})[kind] = page.get("strings", {})
            links = page.get("links", [])
            targets = {}
            for link in links:
                if link["id"] == "proceed-link":
                    target = {"opened_in": "not followed", "url": url}
                elif link["id"]:
                    target = self.follow_link(browser, tab, url, link["id"])
                else:
                    target = {"opened_in": "no id: not followed", "url": link["href"]}
                target.update(text=link["text"], visible=link["visible"],
                              goes_to=where(target["url"], url) if target["url"]
                              else "nothing opens")
                targets[link["id"] or link["text"]] = target
            visible_targets = {k: t for k, t in targets.items() if t["visible"]}
            addresses = [t["url"] or "" for t in targets.values()] + \
                        [link["href"] for link in links]
            self.check("warning-links", f"{kind}: no link points to a Google host",
                       bool(targets) and not any("google" in a.lower() for a in addresses),
                       targets)
            self.check("warning-links", f"{kind}: every link opens VietBrowser's server, "
                       "a browser page, nothing, or (proceed) the site",
                       bool(targets) and all(t["goes_to"] != "elsewhere"
                                             for t in targets.values()), targets)
            self.check("warning-links", f"{kind}: with Details open, \"Learn more\", the "
                       "found-on-list link and the proceed link are shown", all(
                           k in visible_targets for k in
                           ("learn-more-link", "diagnostic-link", "proceed-link")),
                       sorted(visible_targets))
            self.check("warning-links", f"{kind}: \"Learn more\" opens the help page",
                       (targets.get("learn-more-link", {}).get("url") or "").startswith(
                           server + "help/safe-browsing?hl="), targets.get("learn-more-link"))
            self.check("warning-links", f"{kind}: the found-on-list link opens the "
                       "report page for the address", (targets.get(
                           "diagnostic-link", {}).get("url") or "").startswith(
                           f"{server}report?url={urllib.parse.quote(url, safe='')}"),
                       targets.get("diagnostic-link"))
            if kind == "phishing":
                self.check("warning-links", "phishing: \"Let us know\" is shown",
                           "report-error-link" in visible_targets, sorted(visible_targets))
            self.check("warning-links", f"{kind}: no \"Enhanced Protection\" offer shown",
                       "enhanced-protection-link" not in visible_targets,
                       targets.get("enhanced-protection-link"))
            text = page.get("text", "")
            self.check("warning-links", f"{kind}: with Details open, the page names no "
                       "Google service",
                       "Google" not in text, [line for line in text.splitlines()
                                              if "Google" in line][:3])
            result[kind] = {"links": targets,
                            "hidden_strings_naming_google": sorted(
                                k for k, v in page.get("strings", {}).items()
                                if isinstance(v, str) and "Google" in v)}
        return result

    # covers: phishing-protection/warning-pages-link-to-vietbrowser-and-the-data-provider#reporting-a-wrong-warning
    def report_scenario(self, browser: Browser, tab: str) -> dict:
        def reports() -> list[dict]:
            return [r for r in self.service.requests()
                    if str(r.get("path", "")).startswith("/report")
                    or r.get("endpoint") in ("report", "report-page")]
        if "warning-links" not in self.skip and any(
                s["step"] == "warning-links" for s in self.steps):
            raise TestFailure("must run before warning-links, which lets sites through")
        state, _ = self.open_until_warned(browser, tab, SCAM_URL)
        time.sleep(3)   # anything the warning might send on its own
        before = reports()
        followed = self.follow_link(browser, tab, SCAM_URL, "report-error-link")
        self.wait_for("report page request", reports, 10)
        after = reports()
        expected = (f"http://127.0.0.1:{self.sb_port}/report?url="
                    f"{urllib.parse.quote(SCAM_URL, safe='')}")
        self.check("report-a-mistake", "nothing about the warning sent before the click",
                   state.get("type") == "SAFEBROWSING" and not before, before)
        self.check("report-a-mistake", "the click opens a new tab",
                   followed["opened_in"] == "new tab", followed)
        self.check("report-a-mistake", "the new tab is the report page for that address",
                   (followed["url"] or "").startswith(expected), followed["url"])
        self.check("report-a-mistake", "one page visit reached the server",
                   len(after) == 1, after)
        page = self.server_page(browser, followed["url"]) if followed["url"] else ""
        self.check("report-a-mistake", "the page names the list's source",
                   "Source: test." in page, page[:300])
        return {"before_click": before, "followed": followed, "after_click": after}

    def server_page(self, browser: Browser, url: str) -> str:
        """The text of one of the security server's pages, in a new tab."""
        target = browser.send("Target.createTarget", {"url": url})["targetId"]
        try:
            session = browser.send("Target.attachToTarget",
                                   {"targetId": target, "flatten": True})["sessionId"]
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                text = browser.evaluate(session, "document.readyState === 'complete' && "
                                        "document.body ? document.body.innerText : ''")
                if text:
                    return text
                time.sleep(0.2)
            return ""
        finally:
            browser.send("Target.closeTarget", {"targetId": target})

    def vietnamese_strings_scenario(self) -> dict:
        """Design D2 [A]: every string of each kind of warning page has a
        Vietnamese translation. A string that is the same in both languages
        and has words in it was left in English."""
        english, vietnamese = self.page_strings.get("en", {}), self.page_strings.get("vi", {})
        untranslated = {}
        for kind, _ in WARNING_KINDS:
            en, vi = english.get(kind, {}), vietnamese.get(kind, {})
            untranslated[kind] = sorted(
                key for key, value in en.items()
                if key not in NOT_TEXT and isinstance(value, str)
                and len(value.split()) >= 2 and vi.get(key) == value)
        for kind, _ in WARNING_KINDS:
            self.check("vietnamese-strings", f"{kind}: every string is in Vietnamese",
                       kind in english and kind in vietnamese and not untranslated[kind],
                       untranslated[kind] or {"en": len(english.get(kind, {})),
                                              "vi": len(vietnamese.get(kind, {}))})
        return {"untranslated": untranslated,
                "strings": {kind: len(english.get(kind, {})) for kind, _ in WARNING_KINDS},
                "phishing_page": {"en": english.get("phishing", {}),
                                  "vi": vietnamese.get("phishing", {})}}

    # With the server's shortened minimum wait (60 s): the mechanism of
    # phishing-protection/lists-kept-current#regular-update, not its 2-hour run
    # (task 4.3).
    def regular_update_scenario(self, browser: Browser, tab: str) -> dict:
        updates_before = len(self.requests("update"))
        listed_at = time.monotonic()
        self.service.add_urls("SOCIAL_ENGINEERING", "URL", [LATER_URL], "site", "test")
        update = self.wait_for("next list update",
                               lambda: (self.requests("update")[updates_before:] or [None])[0],
                               150)
        waited = round(time.monotonic() - listed_at, 1)
        state, attempts = self.open_until_warned(browser, tab, LATER_URL)
        self.check("regular-update", "address listed after the first update is warned "
                   "about after the next one", state.get("type") == "SAFEBROWSING", state)
        self.check("regular-update", "next update within the server's minimum wait "
                   "(60 s) plus margin", waited <= 120, f"{waited} s")
        # Every update of this browser so far, from the server's log.
        times = [server_time(r) for r in self.requests("update")]
        gaps = [round(b - a, 1) for a, b in zip(times, times[1:])]
        limit = MINIMUM_WAIT_SECONDS + UPDATE_GAP_MARGIN_SECONDS
        self.check("regular-update", f"no two consecutive updates more than "
                   f"{limit} s apart", bool(gaps) and max(gaps) <= limit, gaps)
        return {"seconds_until_next_update": waited, "attempts": attempts,
                "update_time": update["time"], "updates": len(times),
                "seconds_between_updates": gaps}

    # covers: phishing-protection/lists-kept-current#server-unreachable-for-a-day
    def server_unreachable_scenario(self) -> dict:
        name = "server-unreachable"
        profile = self.work / "en" / "profile"
        recorded = read_last_update(profile)
        update_times = [server_time(r) for r in self.requests("update")]
        self.check(name, "the browser recorded its last list update, within 30 s "
                   "after an update request in the server's log",
                   recorded is not None
                   and any(0 <= recorded - t <= 30 for t in update_times),
                   {"recorded": recorded, "server_update_times": update_times[-3:]})
        set_back = time.time() - SET_BACK_HOURS * 3600
        write_last_update(profile, set_back)
        down = DownServer()
        browser = self.start_browser("en", "en-US",
                                     f"http://127.0.0.1:{down.port}/v4")
        detail: dict = {"last_update_set_to": datetime.datetime.fromtimestamp(
            set_back).isoformat(timespec="seconds")}
        try:
            tab = browser.new_tab()
            browser.send("Page.enable", session=tab)
            browser.send("Page.navigate", {"url": "chrome://settings/security"}, tab)
            def settings_row():
                try:
                    return browser.evaluate(tab, OUT_OF_DATE_JS)
                except TestFailure:
                    return None   # the page is between documents
            row = self.wait_for("security settings", settings_row, 20)
            detail["settings"] = row
            when = datetime.datetime.fromtimestamp(set_back)
            self.check(name, "the security settings say that phishing protection "
                       "is out of date", row.get("shown") and
                       "Phishing protection is out of date" in (row.get("text") or ""),
                       row)
            self.check(name, "and give the time of the last update",
                       f"{when.month}/{when.day}/{when.year % 100}" in (row.get("text") or ""),
                       {"expected_date": f"{when.month}/{when.day}/{when.year % 100}",
                        "text": row.get("text")})
            before = len(down.asked("/v4/fullHashes:find"))
            browser.open(tab, START_URL)
            state = browser.open(tab, SCAM_URL)
            lookups = self.wait_for(
                "full-hash request for the listed page",
                lambda: down.asked("/v4/fullHashes:find")[before:], 10)
            listed_prefix = urlhash.full_hash(urlhash.site_expression(SCAM_URL))[:4].hex()
            self.check(name, "the on-device lists are still used: the listed page "
                       "makes a full-hash request for its prefix",
                       any(listed_prefix in r.get("prefixes", []) for r in lookups),
                       {"listed_prefix": listed_prefix, "requests": lookups})
            detail["listed_page_warned_without_server"] = state.get("type") == "SAFEBROWSING"
            detail["listed_page"] = state
            update = self.wait_for("an update attempt",
                                   lambda: down.asked("/v4/threatListUpdates:fetch"),
                                   FIRST_UPDATE_SECONDS)
            detail["failed_update_attempts"] = len(update)
        finally:
            browser.close()
            down.close()
        after = read_last_update(profile)
        self.check(name, "a failed update records nothing",
                   after is not None and abs(after - set_back) < 1,
                   {"after": after, "set_back": set_back})
        return detail

    # Run -----------------------------------------------------------------------

    def run(self) -> None:
        self.seed_lists()
        browser = self.start_browser("en", "en-US")
        try:
            tab = browser.new_tab()
            browser.send("Page.enable", session=tab)
            self.step("update", self.update_scenario)
            self.step("scam-page-en", lambda: self.scam_page_scenario(browser, tab,
                                                                      "scam-page-en"))
            self.step("not-listed", lambda: self.not_listed_scenario(browser, tab))
            self.step("hash-prefix", lambda: self.hash_prefix_scenario(browser, tab))
            self.step("download", lambda: self.download_scenario(browser, tab))
            self.step("fifty-pages", lambda: self.fifty_pages_scenario(browser, tab))
            self.step("regular-update", lambda: self.regular_update_scenario(browser, tab))
            self.step("report-a-mistake", lambda: self.report_scenario(browser, tab))
            self.step("warning-links", lambda: self.warning_links_scenario(browser, tab))
        finally:
            browser.close()
        self.step("server-unreachable", self.server_unreachable_scenario)
        if "scam-page-vi" in self.skip:
            self.step("scam-page-vi", lambda: None)
            return
        english = next((s.get("detail", {}).get("page", {}).get("heading")
                        for s in self.steps if s["step"] == "scam-page-en"
                        and isinstance(s.get("detail"), dict)), None)
        updates = len(self.requests("update"))
        browser = self.start_browser("vi", "vi")

        def vietnamese() -> dict:
            tab = browser.new_tab()
            self.wait_first_update(updates)
            result = self.scam_page_scenario(browser, tab, "scam-page-vi")
            page = result["page"]
            self.check("scam-page-vi", "warning page is in Vietnamese",
                       page.get("lang") == "vi" and page.get("heading")
                       and page.get("heading") != english,
                       {"lang": page.get("lang"), "heading": page.get("heading"),
                        "english_heading": english})
            if "vietnamese-strings" not in self.skip:
                self.collect_strings(browser, tab, "vi")
            return result
        try:
            self.step("scam-page-vi", vietnamese)
        finally:
            browser.close()
        self.step("vietnamese-strings", self.vietnamese_strings_scenario)

    def close(self) -> None:
        self.pages.close()
        self.list_server.shutdown()
        self.list_server.server_close()


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    which = parser.add_mutually_exclusive_group(required=True)
    which.add_argument("--target", help="a build folder under $VB_CHROMIUM_ROOT/src/out")
    which.add_argument("--browser", type=Path)
    parser.add_argument("--skip", action="append", default=[], choices=SCENARIOS)
    parser.add_argument("--keep", action="store_true")
    args = parser.parse_args(argv)
    if sys.platform != "linux":
        print("security_test.py: Linux only for now", file=sys.stderr)
        return 2
    if args.target:
        root = Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser()
        binary = root / "src" / "out" / args.target / "vietbrowser"
    else:
        binary = args.browser
    if not binary.is_file():
        print(f"security_test.py: no browser at {binary}", file=sys.stderr)
        return 2
    work = Path(tempfile.mkdtemp(prefix="vb-security-test-"))
    started = time.monotonic()
    test = SecurityTest(binary, work, set(args.skip))
    try:
        test.run()
    finally:
        test.close()
    ok = bool(test.checks) and all(c["ok"] for c in test.checks)
    report = {
        "verification": LABEL,
        "browser": str(binary),
        "passed": ok,
        "seconds": round(time.monotonic() - started, 1),
        "steps": test.steps,
        "checks": test.checks,
        "page_server_requests": len(test.pages.requests),
        "work_folder": str(work) if (args.keep or not ok) else None,
    }
    print(json.dumps(report, indent=2, ensure_ascii=False, default=str))
    if ok and not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
