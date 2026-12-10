"""Scripted client test of fork/scripts/dbsc_test_site.py (add-scam-and-login-protection,
task 7.3), on Linux.

ScriptedBrowser plays Chromium 156's side of device-bound sessions over real
HTTP, the way net/device_bound_sessions/registration_fetcher.cc does it: it
answers Secure-Session-Registration with a new key and a signed
Secure-Session-Response, keeps the session's cookie, caches
Secure-Session-Challenge, and refreshes (Sec-Secure-Session-Id plus a signed
proof, retrying on 403) when the cookie is missing or expired. A second
ScriptedBrowser with only a copy of the cookie plays the other device.

These are not the spec's scenarios: those need a real browser with its key in
security hardware, and run in task 7.6 on Windows and macOS with this site.

Run: python3 -m unittest discover -s fork/scripts/tests
"""

from __future__ import annotations

import base64
import contextlib
import hashlib
import http.client
import io
import json
import re
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from urllib.parse import urlsplit

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import dbsc_crypto as c  # noqa: E402
import dbsc_test_site as site_module  # noqa: E402

SF_STRING = r'"((?:[^"\\]|\\.)*)"'
PERMITTED_COOKIE_ATTRIBUTES = {"domain", "path", "secure", "httponly", "samesite"}


class FakeClock:
    def __init__(self) -> None:
        self.now = 1_800_000_000.0

    def __call__(self) -> float:
        return self.now

    def advance(self, seconds: float) -> None:
        self.now += seconds


class ScriptedBrowser:
    """A browser profile: a cookie jar, and optionally a device key and a
    device-bound session."""

    MAX_CHALLENGES = 5    # registration_fetcher.cc kMaxChallenges

    def __init__(self, port: int, clock: FakeClock, alg: str | None = "ES256",
                 tls: ssl.SSLContext | None = None) -> None:
        self.port, self.clock, self.alg = port, clock, alg   # alg None: no DBSC support
        self.tls = tls
        self.cookies: dict[str, tuple[str, float]] = {}
        self.session: dict | None = None
        self.key = None
        self.cached_challenge: str | None = None
        self.log: list[tuple[str, str, int]] = []           # (method, path, status)

    # --- HTTP ------------------------------------------------------------------

    def raw(self, method: str, path: str, headers: dict | None = None,
            body: bytes | None = None) -> tuple[int, list[tuple[str, str]], bytes]:
        headers = dict(headers or {})
        jar = [f"{name}={value}" for name, (value, expires) in self.cookies.items()
               if self.clock() < expires]
        if jar:
            headers["Cookie"] = "; ".join(jar)
        connection = (http.client.HTTPSConnection("127.0.0.1", self.port, timeout=10,
                                                  context=self.tls) if self.tls else
                      http.client.HTTPConnection("127.0.0.1", self.port, timeout=10))
        try:
            connection.request(method, path, body=body, headers=headers)
            response = connection.getresponse()
            status, reply_headers, data = response.status, response.getheaders(), response.read()
        finally:
            connection.close()
        self.log.append((method, path, status))
        for name, value in reply_headers:
            if name.lower() == "set-cookie":
                self.store_cookie(value)
        return status, reply_headers, data

    def store_cookie(self, line: str) -> None:
        name, _, rest = line.partition("=")
        value, *attributes = [part.strip() for part in rest.split(";")]
        max_age = next((int(a.split("=", 1)[1]) for a in attributes
                        if a.lower().startswith("max-age=")), None)
        if max_age is not None and max_age <= 0:
            self.cookies.pop(name, None)
        else:
            self.cookies[name] = (value, self.clock() + (max_age or 10 ** 9))

    def get(self, path: str) -> tuple[int, bytes]:
        """A navigation: refreshes first when the session's cookie is missing
        (the deferral of session_service_impl.cc), follows redirects."""
        for _ in range(5):
            self.maybe_refresh(path)
            status, headers, body = self.raw("GET", path)
            location = header(headers, "Location")
            if status in (301, 302, 303, 307) and location:
                path = location
                continue
            return status, body
        raise AssertionError("too many redirects")

    def sign_in(self, user: str = "tester") -> None:
        status, headers, _ = self.raw("POST", "/login", {"Content-Type":
                                                         "application/x-www-form-urlencoded"},
                                      f"user={user}".encode())
        assert status == 200, status
        registration = header(headers, site_module.REGISTRATION_HEADER)
        if registration and self.alg:
            self.register(registration)

    # --- device-bound sessions -----------------------------------------------------

    def new_key(self, alg: str):
        if alg == "ES256":
            private, public = c.es256_generate()
            return {"alg": alg, "jwk": c.es256_public_jwk(public),
                    "sign": lambda data: c.es256_sign(private, data)}
        n, e, d = c.rsa_generate(2048)
        return {"alg": alg, "jwk": c.rsa_public_jwk(n, e),
                "sign": lambda data: c.rs256_sign(n, d, data)}

    def proof(self, challenge: str, with_jwk: bool, key=None) -> str:
        key = key or self.key
        jws_header = {"alg": key["alg"], "typ": "dbsc+jwt"}
        if with_jwk:
            jws_header["jwk"] = key["jwk"]
        return c.encode_jws(jws_header, {"jti": challenge}, key["sign"])

    def register(self, registration: str) -> int:
        match = re.fullmatch(r"\(([A-Z0-9 ]+)\)((?:;[a-z_]+=" + SF_STRING + ")*)", registration)
        assert match, registration
        algs = match.group(1).split()
        params = dict(re.findall(r";([a-z_]+)=" + SF_STRING, match.group(2)))
        assert self.alg in algs, (self.alg, algs)
        self.key = self.new_key(self.alg)
        status, headers, body = self.raw(
            "POST", params["path"],
            {site_module.RESPONSE_HEADER: self.proof(params["challenge"], with_jwk=True),
             "Origin": f"http://127.0.0.1:{self.port}", "Sec-Fetch-Site": "same-origin",
             "Sec-Fetch-Mode": "no-cors", "Sec-Fetch-Dest": "empty"})
        if status == 200:
            config = json.loads(body)
            self.session = {"id": config["session_identifier"],
                            "refresh_url": config["refresh_url"],
                            "cookies": [cred["name"] for cred in config["credentials"]]}
            self.take_challenge(headers)
        return status

    def take_challenge(self, headers) -> None:
        value = header(headers, site_module.CHALLENGE_HEADER)
        if value and self.session:
            match = re.fullmatch(SF_STRING + r";id=" + SF_STRING, value)
            assert match, value
            if match.group(2) == self.session["id"]:
                self.cached_challenge = match.group(1)

    def needs_refresh(self, path: str) -> bool:
        if not self.session or urlsplit(path).path in ("/status", "/favicon.ico",
                                                       self.session["refresh_url"]):
            return False
        return any(name not in self.cookies or self.clock() >= self.cookies[name][1]
                   for name in self.session["cookies"])

    def maybe_refresh(self, path: str) -> str | None:
        return self.refresh() if self.needs_refresh(path) else None

    def refresh(self) -> str:
        """'refreshed', or 'ended' when the site ends the session (any 4xx
        but 403 deletes it, as session_error.cc says)."""
        challenges = 0
        while True:
            headers = {site_module.SESSION_ID_HEADER: self.session["id"]}
            if self.cached_challenge:
                headers[site_module.RESPONSE_HEADER] = self.proof(self.cached_challenge,
                                                                  with_jwk=False)
            status, reply_headers, _ = self.raw("POST", self.session["refresh_url"], headers)
            self.take_challenge(reply_headers)
            if status == 200:
                return "refreshed"
            if status == 403 and challenges < self.MAX_CHALLENGES:
                challenges += 1
                continue
            self.session = None
            return "ended"


def header(headers: list[tuple[str, str]], name: str) -> str | None:
    return next((value for key, value in headers if key.lower() == name.lower()), None)


class DbscTestSiteTest(unittest.TestCase):
    def setUp(self) -> None:
        self.clock = FakeClock()
        self.site = site_module.DbscSite(clock=self.clock, cookie_seconds=600,
                                         plain_cookie_seconds=3600)
        self.server = site_module.make_server(self.site, "127.0.0.1", 0, quiet=True)
        self.port = self.server.server_address[1]
        self.thread = threading.Thread(target=self.server.serve_forever,
                                       kwargs={"poll_interval": 0.02}, daemon=True)
        self.thread.start()

    def tearDown(self) -> None:
        self.server.shutdown()
        self.server.server_close()
        self.thread.join(5)

    def browser(self, alg: str | None = "ES256") -> ScriptedBrowser:
        return ScriptedBrowser(self.port, self.clock, alg)

    def events(self, kind: str) -> list[dict]:
        return [e for e in self.site.status()["events"] if e["event"] == kind]

    def session_state(self, session_id: str) -> dict:
        return next(s for s in self.site.status()["sessions"] if s["id"] == session_id)

    def signed_in(self, alg: str = "ES256") -> ScriptedBrowser:
        device = self.browser(alg)
        device.sign_in()
        self.assertIsNotNone(device.session, "registration failed")
        return device

    # --- protocol shape ------------------------------------------------------------

    def test_headers_and_configuration_use_chromium_156_names(self) -> None:
        device = self.browser()
        status, headers, _ = device.raw("POST", "/login", {}, b"user=tester")
        registration = header(headers, "Secure-Session-Registration")
        self.assertRegex(registration,
                         r'^\(ES256 RS256\);path="/dbsc/register";challenge="[A-Za-z0-9_-]{20,}"$')
        self.assertEqual(device.register(registration), 200)
        status, reply_headers, body = device.raw(
            "POST", "/dbsc/refresh", {"Sec-Secure-Session-Id": device.session["id"],
                                      "Secure-Session-Response":
                                          device.proof(device.cached_challenge, False)})
        self.assertEqual(status, 200)
        config = json.loads(body)
        # The members session_json_utils.cc reads.
        self.assertEqual(config["session_identifier"], device.session["id"])
        self.assertEqual(config["refresh_url"], "/dbsc/refresh")
        self.assertIs(config["scope"]["include_site"], False)
        for rule in config["scope"]["scope_specification"]:
            self.assertIn(rule["type"], ("include", "exclude"))
        [credential] = config["credentials"]
        self.assertEqual((credential["type"], credential["name"]), ("cookie", "vb_auth"))
        names = {part.split("=")[0].strip().lower()
                 for part in credential["attributes"].split(";")}
        self.assertLessEqual(names, PERMITTED_COOKIE_ATTRIBUTES)   # cookie_craving.cc
        # The Set-Cookie line carries the same attributes (CookieCraving::IsSatisfiedBy).
        set_cookie = header(reply_headers, "Set-Cookie")
        self.assertTrue(set_cookie.endswith(credential["attributes"]), set_cookie)
        self.assertRegex(header(reply_headers, "Secure-Session-Challenge"),
                         r'^"[A-Za-z0-9_-]+";id="' + re.escape(device.session["id"]) + '"$')

    def test_session_id_header_quoted_or_not(self) -> None:
        self.assertEqual(site_module.unquote_session_id("abc"), "abc")
        self.assertEqual(site_module.unquote_session_id(' "abc" '), "abc")

    # --- registration -------------------------------------------------------------------

    def test_registration_records_a_valid_proof(self) -> None:
        # Scripted analogue of #session-registered-with-a-test-site (browser run: 7.6).
        device = self.signed_in("ES256")
        [registered] = self.events("registered")
        self.assertEqual((registered["proof"], registered["alg"]), ("valid", "ES256"))
        self.assertEqual(registered["key_thumbprint"],
                         c.public_key_from_jwk(device.key["jwk"], "ES256").thumbprint())
        status, body = device.get("/protected")
        self.assertEqual(status, 200)
        self.assertIn(b"device-bound (ES256", body)

    def test_rs256_registration_and_refresh(self) -> None:
        device = self.signed_in("RS256")
        self.clock.advance(601)
        status, body = device.get("/protected")
        self.assertEqual(status, 200)
        self.assertIn(b"device-bound (RS256", body)
        self.assertEqual(self.session_state(device.session["id"])["refreshes"], 1)

    def test_browser_without_dbsc_keeps_an_ordinary_session(self) -> None:
        # Scripted analogue of #no-security-hardware (browser run: 7.6).
        plain = self.browser(alg=None)
        plain.sign_in()
        status, body = plain.get("/protected")
        self.assertEqual(status, 200)
        self.assertIn(b"an ordinary session", body)
        self.assertEqual(self.events("registration_failed") + self.events("session_ended"), [])

    def test_bad_registrations_are_refused_and_the_sign_in_still_works(self) -> None:
        device = self.browser()
        status, headers, _ = device.raw("POST", "/login", {}, b"user=tester")
        registration = header(headers, site_module.REGISTRATION_HEADER)
        challenge = re.search(r'challenge="([^"]+)"', registration).group(1)
        signer, named = device.new_key("ES256"), device.new_key("ES256")
        forged = c.encode_jws({"alg": "ES256", "typ": "dbsc+jwt", "jwk": named["jwk"]},
                              {"jti": challenge}, signer["sign"])
        wrong_typ = c.encode_jws({"alg": "ES256", "typ": "JWT", "jwk": signer["jwk"]},
                                 {"jti": challenge}, signer["sign"])
        for token in (forged, wrong_typ, None):
            status, _, _ = device.raw("POST", "/dbsc/register",
                                      {site_module.RESPONSE_HEADER: token} if token else {})
            self.assertEqual(status, 400)
        # The challenge was used up by the forged attempt: even a good proof fails now.
        device.key = signer
        status, _, _ = device.raw("POST", "/dbsc/register", {
            site_module.RESPONSE_HEADER: device.proof(challenge, with_jwk=True)})
        self.assertEqual(status, 400)
        self.assertEqual(len(self.events("registration_failed")), 4)
        self.assertEqual(device.get("/protected")[0], 200)   # ordinary session

    # --- refresh ------------------------------------------------------------------------

    def test_refresh_with_a_valid_proof(self) -> None:
        device = self.signed_in()
        self.clock.advance(601)    # the short-lived cookie expired
        status, _ = device.get("/protected")
        self.assertEqual(status, 200)
        self.assertEqual(self.events("challenge_issued"), [])   # cached challenge used
        # Without a cached challenge: 403 with a challenge, then a signed retry.
        device.cached_challenge = None
        self.clock.advance(601)
        self.assertEqual(device.get("/protected")[0], 200)
        self.assertEqual(len(self.events("challenge_issued")), 1)
        state = self.session_state(device.session["id"])
        self.assertEqual((state["state"], state["refreshes"]), ("bound", 2))

    def test_proof_over_an_old_challenge_gets_a_new_challenge(self) -> None:
        device = self.signed_in()
        old = device.cached_challenge
        device.refresh()
        status, headers, _ = device.raw("POST", "/dbsc/refresh", {
            site_module.SESSION_ID_HEADER: device.session["id"],
            site_module.RESPONSE_HEADER: device.proof(old, with_jwk=False)})
        self.assertEqual(status, 403)
        self.assertIsNotNone(header(headers, site_module.CHALLENGE_HEADER))
        self.assertEqual(self.session_state(device.session["id"])["state"], "bound")

    def test_replaced_cookie_stops_working_after_the_grace_period(self) -> None:
        device = self.signed_in()
        old_cookie = dict(device.cookies)
        self.assertEqual(device.refresh(), "refreshed")
        replay = self.browser(alg=None)
        replay.cookies = old_cookie
        self.assertEqual(replay.get("/protected")[0], 200)
        self.clock.advance(site_module.ROTATION_GRACE_SECONDS + 1)
        self.assertEqual(replay.get("/protected")[0], 401)
        self.assertEqual(device.get("/protected")[0], 200)

    # --- the session ends when the proof fails or is missing ------------------------------------

    def test_copied_cookie_ends_the_session_when_the_site_asks_for_proof(self) -> None:
        # Scripted analogue of #copied-cookie-used-elsewhere (browser run: 7.6).
        device = self.signed_in()
        other = self.browser(alg=None)          # another device: the cookie, no key
        other.cookies = dict(device.cookies)
        # Until the site asks for proof, a copied short-lived cookie works:
        # that window is what --cookie-seconds bounds.
        self.assertEqual(other.get("/protected")[0], 200)
        status, body = other.get("/ask-for-proof")
        self.assertEqual(status, 401)
        state = self.session_state(device.session["id"])
        self.assertEqual(state["state"], "ended")
        self.assertIn("no proof after the site asked", state["ended_reason"])
        # The real device's cookie stopped working too, and its refresh is refused.
        self.assertEqual(device.get("/protected")[0], 401)
        self.assertEqual(device.refresh(), "ended")

    def test_device_with_the_key_passes_when_the_site_asks_for_proof(self) -> None:
        device = self.signed_in()
        status, _ = device.get("/ask-for-proof")
        self.assertEqual(status, 200)
        self.assertEqual(len(self.events("asked_proof_valid")), 1)
        self.assertEqual(self.session_state(device.session["id"])["state"], "bound")
        self.assertEqual(device.log[-3:], [("GET", "/ask-for-proof", 303),
                                           ("POST", "/dbsc/refresh", 200),
                                           ("GET", f"/protected?proof_for={device.session['id']}",
                                            200)])

    def test_wrong_proof_from_another_device_ends_the_session(self) -> None:
        device = self.signed_in()
        thief = self.browser("ES256")
        thief.cookies = dict(device.cookies)
        thief.key = thief.new_key("ES256")                 # not the registered key
        thief.session = dict(device.session)               # knows the session id
        self.assertEqual(thief.refresh(), "ended")
        [failed] = self.events("proof_failed")
        self.assertIn("does not verify with the registered key", failed["reason"])
        state = self.session_state(device.session["id"])
        self.assertEqual(state["state"], "ended")
        self.assertEqual(thief.get("/protected")[0], 401)
        self.assertEqual(device.get("/protected")[0], 401)   # cookie revoked at once
        self.clock.advance(601)
        self.assertEqual(device.get("/protected")[0], 401)
        self.assertIsNone(device.session)                  # its refresh was refused

    def test_missing_proof_ends_the_session(self) -> None:
        device = self.signed_in()
        statuses = []
        for _ in range(site_module.MISSING_PROOF_LIMIT + 1):
            status, _, body = device.raw("POST", "/dbsc/refresh", {
                site_module.SESSION_ID_HEADER: device.session["id"]})
            statuses.append(status)
        self.assertEqual(statuses, [403] * site_module.MISSING_PROOF_LIMIT + [401])
        self.assertEqual(json.loads(body)["continue"], False)
        self.assertEqual(self.session_state(device.session["id"])["state"], "ended")
        self.assertEqual(device.get("/protected")[0], 401)

    def test_event_log_and_status_never_hold_cookie_values(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            self.site.log_path = Path(tmp) / "events.jsonl"
            device = self.signed_in()
            device.get("/ask-for-proof")
            status, _, body = device.raw("GET", "/status")
            written = self.site.log_path.read_text()
        self.assertEqual(status, 200)
        self.assertIn('"registered"', written)
        self.assertGreaterEqual(len(self.site.tokens), 3)
        for token in self.site.tokens:
            self.assertNotIn(token, body.decode())
            self.assertNotIn(token, written)

    def test_main_refuses_an_unknown_algorithm_or_plain_http_by_default(self) -> None:
        with contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(site_module.main(["--algs", "HS256", "--port", "0",
                                               "--plain-http"]), 2)
            self.assertEqual(site_module.main(["--port", "0"]), 2)
        self.assertIn("algorithms must be among", err.getvalue())
        self.assertIn("Chromium ignores Secure-Session-* headers without valid TLS",
                      err.getvalue())


@unittest.skipUnless(shutil.which("openssl"), "openssl not installed")
class TlsTest(unittest.TestCase):
    """Browsers need HTTPS (url_request_http_job.cc reads DBSC headers only
    with valid TLS): the TLS path and the printed SPKI hash."""

    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.cert, self.key = Path(tmp.name) / "cert.pem", Path(tmp.name) / "key.pem"
        subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt",
                        "ec_paramgen_curve:P-256", "-nodes", "-days", "2", "-subj",
                        "/CN=localhost", "-addext", "subjectAltName=DNS:localhost,IP:127.0.0.1",
                        "-keyout", str(self.key), "-out", str(self.cert)],
                       check=True, capture_output=True)

    def test_spki_hash_matches_openssl(self) -> None:
        public_pem = subprocess.run(["openssl", "x509", "-in", str(self.cert), "-pubkey",
                                     "-noout"], check=True, capture_output=True,
                                    text=True).stdout
        spki = base64.b64decode("".join(line for line in public_pem.splitlines()
                                        if not line.startswith("-----")))
        self.assertEqual(site_module.certificate_spki_sha256(self.cert),
                         base64.b64encode(hashlib.sha256(spki).digest()).decode())

    def test_registration_and_refresh_over_https_with_secure_cookies(self) -> None:
        clock = FakeClock()
        site = site_module.DbscSite(clock=clock, secure_cookies=True)
        server = site_module.make_server(site, "127.0.0.1", 0, self.cert, self.key, quiet=True)
        thread = threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.02},
                                  daemon=True)
        thread.start()
        self.addCleanup(thread.join, 5)
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        idle = socket.create_connection(("127.0.0.1", server.server_address[1]))
        self.addCleanup(idle.close)   # a client that never handshakes blocks nobody
        context = ssl.create_default_context(cafile=str(self.cert))
        device = ScriptedBrowser(server.server_address[1], clock, "ES256", tls=context)
        status, headers, _ = device.raw("POST", "/login", {}, b"user=tester")
        self.assertIn("; Secure", header(headers, "Set-Cookie"))
        self.assertEqual(device.register(header(headers, site_module.REGISTRATION_HEADER)), 200)
        clock.advance(601)
        self.assertEqual(device.get("/protected")[0], 200)
        self.assertEqual([e["event"] for e in site.status()["events"]][-2:],
                         ["refreshed", "protected_ok"])


if __name__ == "__main__":
    unittest.main()
