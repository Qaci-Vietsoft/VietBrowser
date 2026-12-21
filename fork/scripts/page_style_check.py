#!/usr/bin/env python3
"""VietBrowser's own pages in the VietSoft style, checked in a built
VietBrowser (add-vietsoft-visual-identity, task 4.2, design D7).

Starts the security server of services/security-server in test mode, on this
machine, with one synthetic listed address for the report page. Starts the
built browser with a new, temporary profile, where every host name except
127.0.0.1 fails to resolve, and drives it over the DevTools protocol on a pipe
(the harness of security_test.py). Opens the help page and the report page in
Vietnamese, in light mode and then in emulated dark mode.

Checks (spec visual-identity), each against the test-mode server:
  help-vi  vietsoft-style-on-vietbrowsers-own-pages#help-page-in-vietnamese:
           document.fonts.check('16px "Be Vietnam Pro"', "ặữĐ") is true once
           the fonts have loaded, a loaded Be Vietnam Pro face covers those
           letters, the body's computed font starts with Be Vietnam Pro, and
           the computed colours are the light tokens of tokens.json.
  dark     #dark-mode: with prefers-color-scheme emulated as dark, the
           computed colours are the dark tokens.
  hosts    page-resources-from-vietbrowsers-own-server#no-request-to-another-host:
           every request the pages make goes to the server's own address, and
           every asset loads.
  focus    accessible-vietbrowser-pages#keyboard-focus: after Tab, the focused
           field, button and link each have a computed 3 px solid outline in
           vs-ring.
  csp      no Content Security Policy violation: none reported to a
           securitypolicyviolation listener, and none in the console.

  page_style_check.py --target linux-dev [--keep]
  page_style_check.py --browser PATH

Linux only for now (headless Ozone platform). Exit status: 0 when every check
passes, 1 when a check fails, 2 when the check could not run. Prints a JSON
report; the temporary folder is kept when a check fails or with --keep.
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
import tempfile
import time
import urllib.parse
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from security_test import REPO, Browser, TestFailure  # noqa: E402
from vbsecurity.server import Service, serve_in_thread  # noqa: E402  (path set by security_test)

LABEL = "test-mode security server on this machine (Linux, headless)"
TOKENS = REPO / "design" / "vietsoft" / "tokens.json"
VIETNAMESE_LETTERS = "ặữĐ"
REPORTED_URL = "http://scam.test/dang-nhap"
FONT_CHECK = f"16px \"Be Vietnam Pro\""

# Recorded before any page script: CSP violations the page reports.
VIOLATIONS_JS = """
window.__vbViolations = [];
document.addEventListener('securitypolicyviolation', e => window.__vbViolations.push(
    {directive: e.violatedDirective, blocked: e.blockedURI}));
"""

# What a page shows: its fonts and computed colours. Selectors name the parts
# of the pages in services/security-server/vbsecurity/pages.py.
PAGE_JS = """(async () => {
  await document.fonts.ready;
  await document.fonts.load(%(font)s, %(letters)s);
  const style = sel => { const e = document.querySelector(sel); return e && getComputedStyle(e); };
  const get = (sel, prop) => { const s = style(sel); return s ? s[prop] : null; };
  return {
    url: location.href,
    lang: document.documentElement.lang,
    fontsCheck: document.fonts.check(%(font)s, %(letters)s),
    loadedFaces: [...document.fonts].filter(f => f.status === 'loaded').map(
        f => ({family: f.family, weight: f.weight, unicodeRange: f.unicodeRange})),
    bodyFont: get('body', 'fontFamily'),
    colours: {
      'page background': get('body', 'backgroundColor'),
      'body text': get('body', 'color'),
      'card background': get('.card', 'backgroundColor'),
      'heading': get('h1', 'color'),
      'notice background': get('.msg.warn', 'backgroundColor'),
      'notice text': get('.msg.warn', 'color'),
      'link': get('.card > p > a', 'color'),
      'field border': get('textarea', 'borderTopColor'),
      'field background': get('textarea', 'backgroundColor'),
      'button background': get('button', 'backgroundColor'),
      'button text': get('button', 'color'),
    },
    violations: window.__vbViolations || [],
  };
})()"""

# The focused element and its computed outline.
FOCUS_JS = """(() => {
  const e = document.activeElement;
  if (!e || e === document.body) return null;
  const s = getComputedStyle(e);
  return {tag: e.tagName.toLowerCase(), text: (e.innerText || e.name || '').trim().slice(0, 40),
          focusVisible: e.matches(':focus-visible'), outlineStyle: s.outlineStyle,
          outlineWidth: s.outlineWidth, outlineColor: s.outlineColor};
})()"""

# Which token each computed colour must equal, by mode; None where the part is
# not on the page. In light mode a link takes vs-primary-strong; in dark mode
# vs-secondary (the pack's own dark rule).
COLOUR_TOKENS = {
    "page background": "vs-bg",
    "body text": "vs-fg",
    "card background": "vs-card",
    "heading": "vs-heading",
    "notice background": "vs-wait-bg",
    "notice text": "vs-wait-fg",
    "link": {"light": "vs-primary-strong", "dark": "vs-secondary"},
    "field border": "vs-muted-fg",
    "field background": "vs-bg",
    "button background": "vs-primary-strong",
    "button text": "vs-on-primary",
}


# --- Pure parts (unit-tested in tests/test_page_style_check.py) ---------------


def css_rgb(hex_colour: str) -> str:
    """#RRGGBB as a computed CSS colour, "rgb(r, g, b)"."""
    value = hex_colour.lstrip("#")
    r, g, b = (int(value[i:i + 2], 16) for i in (0, 2, 4))
    return f"rgb({r}, {g}, {b})"


def token_colours(tokens: dict, mode: str) -> dict[str, str]:
    """Each colour token's value in a mode, as a computed CSS colour."""
    out = {}
    for entry in tokens["color"]["tokens"]:
        value = entry["value"]
        value = value[mode] if isinstance(value, dict) else value
        if value.startswith("#") and len(value) == 7:
            out[entry["name"]] = css_rgb(value)
    return out


def colour_mismatches(shown: dict[str, str | None], tokens: dict, mode: str) -> list[dict]:
    """The parts whose computed colour is not their token's, in a mode. Parts
    the page lacks (None) are skipped."""
    colours = token_colours(tokens, mode)
    wrong = []
    for part, colour in shown.items():
        if colour is None:
            continue
        name = COLOUR_TOKENS[part]
        name = name[mode] if isinstance(name, dict) else name
        if colour != colours[name]:
            wrong.append({"part": part, "token": name, "expected": colours[name], "shown": colour})
    return wrong


def covers(unicode_range: str, letters: str) -> bool:
    """Whether a @font-face unicode-range ("U+0102-0103, U+1EA0-1EF9") covers
    every letter."""
    spans = []
    for part in unicode_range.replace(" ", "").split(","):
        if not part:
            continue
        low, _, high = part[2:].partition("-")
        spans.append((int(low, 16), int(high or low, 16)))
    return all(any(lo <= ord(c) <= hi for lo, hi in spans) for c in letters)


def requests_of(events: list[dict], session: str, since: int = 0) -> list[dict]:
    """The page's requests (Network.requestWillBeSent) and their responses
    (Network.responseReceived, Network.loadingFailed), from the events."""
    by_id: dict[str, dict] = {}
    for event in events[since:]:
        if event.get("sessionId") != session:
            continue
        params = event.get("params", {})
        method = event.get("method")
        if method == "Network.requestWillBeSent":
            by_id.setdefault(params["requestId"], {})["url"] = params["request"]["url"]
        elif method == "Network.responseReceived":
            by_id.setdefault(params["requestId"], {})["status"] = params["response"]["status"]
        elif method == "Network.loadingFailed":
            by_id.setdefault(params["requestId"], {})["failed"] = params.get("errorText", "")
    return [r for r in by_id.values() if "url" in r]


def other_hosts(requests: list[dict], origin: str) -> list[str]:
    """The requested addresses that are not on `origin` (scheme://host:port)."""
    own = urllib.parse.urlsplit(origin)
    return sorted({r["url"] for r in requests
                   if (urllib.parse.urlsplit(r["url"]).scheme,
                       urllib.parse.urlsplit(r["url"]).netloc) != (own.scheme, own.netloc)})


def failed_assets(requests: list[dict]) -> list[dict]:
    """Requests for /assets/ that did not answer 200."""
    return [r for r in requests if urllib.parse.urlsplit(r["url"]).path.startswith("/assets/")
            and (r.get("status") != 200 or "failed" in r)]


def csp_messages(events: list[dict], session: str, since: int = 0) -> list[str]:
    """Console entries (Log.entryAdded) about the Content Security Policy."""
    out = []
    for event in events[since:]:
        if event.get("sessionId") != session or event.get("method") != "Log.entryAdded":
            continue
        entry = event["params"]["entry"]
        if "Content Security Policy" in entry.get("text", "") or entry.get("source") == "security":
            out.append(entry.get("text", ""))
    return out


def outline_problem(focus: dict | None, ring: str) -> str:
    """Why a focused element's outline is not the 3 px ring, or ""."""
    if not focus:
        return "nothing has focus"
    if not focus["focusVisible"]:
        return "not :focus-visible"
    if (focus["outlineStyle"], focus["outlineWidth"]) != ("solid", "3px"):
        return f"outline {focus['outlineWidth']} {focus['outlineStyle']}"
    if focus["outlineColor"] != ring:
        return f"outline colour {focus['outlineColor']}, expected {ring}"
    return ""


# --- The check ------------------------------------------------------------------


class PageStyleCheck:
    def __init__(self, binary: Path, work: Path) -> None:
        self.binary = binary
        self.work = work
        self.tokens = json.loads(TOKENS.read_text(encoding="utf-8"))
        self.checks: list[dict] = []
        self.steps: list[dict] = []
        self.service = Service(test_mode=True, minimum_wait_seconds=60)
        self.service.add_urls("SOCIAL_ENGINEERING", "URL", [REPORTED_URL], "site",
                              "test-feed-vn")
        self.server, _ = serve_in_thread(self.service)
        self.origin = f"http://127.0.0.1:{self.server.server_address[1]}"

    def check(self, name: str, what: str, ok: bool, detail="") -> None:
        self.checks.append({"check": name, "what": what, "ok": bool(ok), "detail": detail})

    def step(self, name: str, action) -> None:
        start = time.monotonic()
        try:
            detail = action()
            error = None
        except TestFailure as failure:
            detail, error = None, str(failure)
            self.check(name, "the step ran", False, error)
        self.steps.append({"step": name, "seconds": round(time.monotonic() - start, 1),
                           "error": error, "detail": detail})

    def start_browser(self) -> Browser:
        home = self.work / "home"
        profile = self.work / "profile"
        for folder in (home, profile):
            folder.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ)
        env.update(HOME=str(home), XDG_CONFIG_HOME=str(home / "config"),
                   XDG_CACHE_HOME=str(home / "cache"), XDG_DATA_HOME=str(home / "data"),
                   LANGUAGE="vi")
        args = [f"--user-data-dir={profile}", "--no-first-run", "--no-default-browser-check",
                "--password-store=basic", "--ozone-platform=headless",
                # Every name but 127.0.0.1 fails: the run stays on this machine.
                "--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1",
                "about:blank"]
        return Browser(self.binary, args, env, self.work / "browser.log")

    def evaluate(self, browser: Browser, tab: str, expression: str):
        result = browser.send("Runtime.evaluate", {"expression": expression,
                                                   "returnByValue": True,
                                                   "awaitPromise": True}, tab)
        if "exceptionDetails" in result:
            raise TestFailure(f"page script failed: {result['exceptionDetails'].get('text')}")
        return result.get("result", {}).get("value")

    def open(self, browser: Browser, tab: str, path: str) -> dict:
        """Opens a page of the server, waits for it to load, and returns what
        it shows."""
        url = self.origin + path
        browser.open(tab, url)
        return self.evaluate(browser, tab, PAGE_JS % {
            "font": json.dumps(FONT_CHECK), "letters": json.dumps(VIETNAMESE_LETTERS)})

    def pages(self) -> list[str]:
        return ["/help/safe-browsing?hl=vi",
                "/report?hl=vi&url=" + urllib.parse.quote(REPORTED_URL, safe="")]

    def look(self, browser: Browser, tab: str, mode: str) -> list[dict]:
        browser.send("Emulation.setEmulatedMedia", {"features": [
            {"name": "prefers-color-scheme", "value": mode}]}, tab)
        shown = []
        for path in self.pages():
            since = len(browser.events)
            page = self.open(browser, tab, path)
            time.sleep(0.3)  # late events (responses of the last fonts)
            requests = requests_of(browser.events, tab, since)
            name = "help-vi" if mode == "light" else "dark"
            where = f"{path} ({mode})"
            self.check(name, f"{where}: page in Vietnamese", page["lang"] == "vi", page["lang"])
            compared = [part for part, colour in page["colours"].items() if colour is not None]
            self.check(name, f"{where}: colours are the {mode} tokens",
                       len(compared) >= 6
                       and not colour_mismatches(page["colours"], self.tokens, mode),
                       colour_mismatches(page["colours"], self.tokens, mode) or page["colours"])
            self.check("hosts", f"{where}: no request to another host",
                       bool(requests) and not other_hosts(requests, self.origin),
                       other_hosts(requests, self.origin) or sorted(r["url"] for r in requests))
            self.check("hosts", f"{where}: every asset loads", not failed_assets(requests),
                       failed_assets(requests))
            self.check("csp", f"{where}: no Content Security Policy violation",
                       not page["violations"] and not csp_messages(browser.events, tab, since),
                       page["violations"] + csp_messages(browser.events, tab, since))
            shown.append({"path": path, "mode": mode, "page": page,
                          "requests": sorted(r["url"] for r in requests)})
        return shown

    def help_page_fonts(self, shown: list[dict]) -> None:
        page = next(s["page"] for s in shown if s["path"].startswith("/help/"))
        faces = [f for f in page["loadedFaces"] if f["family"].strip('"') == "Be Vietnam Pro"
                 and covers(f["unicodeRange"], VIETNAMESE_LETTERS)]
        self.check("help-vi", f"document.fonts.check({FONT_CHECK!r}, {VIETNAMESE_LETTERS!r})",
                   page["fontsCheck"] is True, page["fontsCheck"])
        self.check("help-vi", "a loaded Be Vietnam Pro face covers " + VIETNAMESE_LETTERS,
                   bool(faces), faces or page["loadedFaces"])
        self.check("help-vi", "the body's font is Be Vietnam Pro",
                   (page["bodyFont"] or "").startswith('"Be Vietnam Pro"'), page["bodyFont"])

    def keyboard_focus(self, browser: Browser, tab: str) -> list[dict]:
        browser.send("Emulation.setEmulatedMedia", {"features": [
            {"name": "prefers-color-scheme", "value": "light"}]}, tab)
        browser.send("Emulation.setFocusEmulationEnabled", {"enabled": True}, tab)
        self.open(browser, tab, self.pages()[1])
        ring = token_colours(self.tokens, "light")["vs-ring"]
        seen: dict[str, dict] = {}
        for _ in range(8):
            for kind in ("keyDown", "keyUp"):
                browser.send("Input.dispatchKeyEvent", {
                    "type": kind, "key": "Tab", "code": "Tab",
                    "windowsVirtualKeyCode": 9, "nativeVirtualKeyCode": 9}, tab)
            focus = self.evaluate(browser, tab, FOCUS_JS)
            if focus and focus["tag"] not in seen:
                seen[focus["tag"]] = focus
        for tag, what in (("textarea", "the comment field"), ("button", "the send button"),
                          ("a", "a link")):
            problem = outline_problem(seen.get(tag), ring)
            self.check("focus", f"{what} shows a 3 px outline in vs-ring after Tab",
                       not problem, problem or seen.get(tag))
        return list(seen.values())

    def run(self) -> None:
        browser = self.start_browser()
        try:
            tab = browser.new_tab()
            for domain in ("Page", "Network", "Log", "Runtime"):
                browser.send(f"{domain}.enable", session=tab)
            browser.send("Page.addScriptToEvaluateOnNewDocument",
                         {"source": VIOLATIONS_JS}, tab)
            light: list[dict] = []

            def light_pages() -> list[dict]:
                light.extend(self.look(browser, tab, "light"))
                self.help_page_fonts(light)
                return light
            self.step("light", light_pages)
            self.step("dark", lambda: self.look(browser, tab, "dark"))
            self.step("focus", lambda: self.keyboard_focus(browser, tab))
        finally:
            browser.close()

    def close(self) -> None:
        self.server.shutdown()
        self.server.server_close()


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    which = parser.add_mutually_exclusive_group(required=True)
    which.add_argument("--target", help="a build folder under $VB_CHROMIUM_ROOT/src/out")
    which.add_argument("--browser", type=Path)
    parser.add_argument("--keep", action="store_true")
    args = parser.parse_args(argv)
    if sys.platform != "linux":
        print("page_style_check.py: Linux only for now", file=sys.stderr)
        return 2
    if args.target:
        root = Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser()
        binary = root / "src" / "out" / args.target / "vietbrowser"
    else:
        binary = args.browser
    if not binary.is_file():
        print(f"page_style_check.py: no browser at {binary}", file=sys.stderr)
        return 2
    work = Path(tempfile.mkdtemp(prefix="vb-page-style-"))
    started = time.monotonic()
    check = PageStyleCheck(binary, work)
    try:
        check.run()
    finally:
        check.close()
    ok = bool(check.checks) and all(c["ok"] for c in check.checks)
    report = {
        "verification": LABEL,
        "browser": str(binary),
        "passed": ok,
        "seconds": round(time.monotonic() - started, 1),
        "checks": check.checks,
        "steps": check.steps,
        "work_folder": str(work) if (args.keep or not ok) else None,
    }
    print(json.dumps(report, indent=2, ensure_ascii=False, default=str))
    if ok and not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
