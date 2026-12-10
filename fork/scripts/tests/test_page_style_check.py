"""Tests for fork/scripts/page_style_check.py (add-vietsoft-visual-identity,
task 4.2).

Run: python3 -m unittest discover -s fork/scripts/tests

These cover the parts that need no browser: reading the tokens, comparing
computed colours, unicode ranges, the page's requests and console entries
from DevTools events, and the focus outline. The check itself runs against a
build: page_style_check.py --target linux-dev.
"""

from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import page_style_check as check  # noqa: E402

TOKENS = json.loads(check.TOKENS.read_text(encoding="utf-8"))


def network(session: str, request_id: str, url: str, status: int | None = 200,
            failed: str | None = None) -> list[dict]:
    events = [{"sessionId": session, "method": "Network.requestWillBeSent",
               "params": {"requestId": request_id, "request": {"url": url}}}]
    if status is not None:
        events.append({"sessionId": session, "method": "Network.responseReceived",
                       "params": {"requestId": request_id, "response": {"status": status}}})
    if failed is not None:
        events.append({"sessionId": session, "method": "Network.loadingFailed",
                       "params": {"requestId": request_id, "errorText": failed}})
    return events


class ColourTest(unittest.TestCase):
    def test_css_rgb(self):
        self.assertEqual(check.css_rgb("#4338ca"), "rgb(67, 56, 202)")
        self.assertEqual(check.css_rgb("FFFFFF"), "rgb(255, 255, 255)")

    def test_token_colours_per_mode_and_single_values(self):
        light, dark = check.token_colours(TOKENS, "light"), check.token_colours(TOKENS, "dark")
        self.assertEqual(light["vs-card"], "rgb(255, 255, 255)")
        self.assertEqual(dark["vs-card"], "rgb(28, 28, 30)")
        self.assertEqual(light["vs-on-primary"], dark["vs-on-primary"])  # one value for both
        self.assertNotIn("vs-pattern", light)  # not a #RRGGBB colour

    def test_every_part_names_a_token(self):
        for mode in ("light", "dark"):
            colours = check.token_colours(TOKENS, mode)
            for part, name in check.COLOUR_TOKENS.items():
                name = name[mode] if isinstance(name, dict) else name
                self.assertIn(name, colours, part)

    def test_mismatches_name_the_part_and_skip_missing_parts(self):
        light = check.token_colours(TOKENS, "light")
        shown = {"page background": light["vs-bg"], "link": light["vs-secondary"],
                 "button text": None}
        self.assertEqual(check.colour_mismatches(shown, TOKENS, "light"), [
            {"part": "link", "token": "vs-primary-strong", "expected": light["vs-primary-strong"],
             "shown": light["vs-secondary"]}])
        dark = check.token_colours(TOKENS, "dark")
        self.assertEqual(check.colour_mismatches({"link": dark["vs-secondary"]}, TOKENS, "dark"), [])


class FontTest(unittest.TestCase):
    def test_unicode_range_covers(self):
        vietnamese = "U+0102-0103, U+0110-0111, U+1EA0-1EF9, U+20AB"
        self.assertTrue(check.covers(vietnamese, "ặữĐ"))
        self.assertFalse(check.covers("U+0000-00FF, U+0131", "ặữĐ"))
        self.assertTrue(check.covers("U+20AB", "₫"))


class EventsTest(unittest.TestCase):
    ORIGIN = "http://127.0.0.1:8443"

    def test_requests_of_one_session_since_a_point(self):
        events = (network("other", "0", "http://x.test/") + network("T", "1", "http://old/")
                  + network("T", "2", self.ORIGIN + "/assets/page.1.css")
                  + network("T", "3", self.ORIGIN + "/assets/f.woff2", status=None, failed="net::ERR"))
        requests = check.requests_of(events, "T", since=4)
        self.assertEqual(requests, [{"url": self.ORIGIN + "/assets/page.1.css", "status": 200},
                                    {"url": self.ORIGIN + "/assets/f.woff2", "failed": "net::ERR"}])

    def test_other_hosts(self):
        requests = [{"url": self.ORIGIN + "/help/x"}, {"url": "https://fonts.example/f.woff2"},
                    {"url": "http://127.0.0.1:9999/x"}, {"url": "https://127.0.0.1:8443/x"}]
        self.assertEqual(check.other_hosts(requests, self.ORIGIN),
                         ["http://127.0.0.1:9999/x", "https://127.0.0.1:8443/x",
                          "https://fonts.example/f.woff2"])

    def test_failed_assets_ignore_other_paths(self):
        requests = [{"url": self.ORIGIN + "/favicon.ico", "status": 404},
                    {"url": self.ORIGIN + "/assets/a.css", "status": 200},
                    {"url": self.ORIGIN + "/assets/b.svg", "status": 404},
                    {"url": self.ORIGIN + "/assets/c.woff2", "failed": "net::ERR_BLOCKED"}]
        self.assertEqual([r["url"].rsplit("/", 1)[1] for r in check.failed_assets(requests)],
                         ["b.svg", "c.woff2"])

    def test_csp_messages(self):
        events = [
            {"sessionId": "T", "method": "Log.entryAdded", "params": {"entry": {
                "source": "security", "text": "Refused to apply inline style because it "
                                              "violates the following Content Security Policy"}}},
            {"sessionId": "T", "method": "Log.entryAdded", "params": {"entry": {
                "source": "network", "text": "Failed to load resource: 404"}}},
            {"sessionId": "U", "method": "Log.entryAdded", "params": {"entry": {
                "source": "security", "text": "Content Security Policy"}}},
        ]
        self.assertEqual(len(check.csp_messages(events, "T")), 1)
        self.assertEqual(check.csp_messages(events, "T", since=1), [])


class FocusTest(unittest.TestCase):
    RING = "rgb(67, 56, 202)"

    def focus(self, **changes):
        base = {"tag": "button", "text": "Send", "focusVisible": True, "outlineStyle": "solid",
                "outlineWidth": "3px", "outlineColor": self.RING}
        return {**base, **changes}

    def test_outline_problems(self):
        self.assertEqual(check.outline_problem(self.focus(), self.RING), "")
        self.assertEqual(check.outline_problem(None, self.RING), "nothing has focus")
        self.assertEqual(check.outline_problem(self.focus(focusVisible=False), self.RING),
                         "not :focus-visible")
        self.assertEqual(check.outline_problem(self.focus(outlineStyle="none", outlineWidth="0px"),
                                               self.RING), "outline 0px none")
        self.assertIn("outline colour", check.outline_problem(
            self.focus(outlineColor="rgb(0, 0, 0)"), self.RING))


if __name__ == "__main__":
    unittest.main()
