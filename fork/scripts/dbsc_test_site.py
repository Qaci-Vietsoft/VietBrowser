#!/usr/bin/env python3
"""Local device-bound session (DBSC) test site (add-scam-and-login-protection,
task 7.3, design D5; spec stored-login-protection, "Stolen sign-in cookies stop
working on another device").

The server side of Device Bound Session Credentials, as Chromium 156 speaks it,
for the browser runs of task 7.6 on Windows and macOS. Standard library only
(signatures in dbsc_crypto.py). Its scripted client test on Linux is
tests/test_dbsc_test_site.py. During task 7.3 the Linux development build
(156.0.8078.149) with software keys (see net/base/features.cc below) also
registered, refreshed (ES256 and RS256) and lost its session to a copied
cookie against it: a protocol check only, since the spec's scenarios need
security hardware and are task 7.6's.

  dbsc_test_site.py --tls-cert cert.pem --tls-key key.pem [--host 127.0.0.1]
                    [--port 8765] [--cookie-seconds 600]
                    [--plain-cookie-seconds 3600] [--algs ES256,RS256]
                    [--log events.jsonl] [--plain-http]

It needs HTTPS with a certificate the browser accepts without an error, even
on localhost: Chromium reads the Secure-Session-* response headers only on a
response with valid TLS (ProcessDeviceBoundSessionsHeader in
net/url_request/url_request_http_job.cc returns early when
!ssl_info.is_valid() or the certificate status has an error). The localhost
exception of IsSecure (session_binding_utils.cc) covers only the endpoint
URLs. Over plain http a browser silently keeps an ordinary session, which
would look like #no-security-hardware, so --plain-http (for scripted clients)
must be asked for. A test certificate:

  openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 30 \
      -subj /CN=localhost -addext subjectAltName=DNS:localhost,IP:127.0.0.1 \
      -keyout key.pem -out cert.pem

Either trust cert.pem in the test machine's certificate store, or start the
browser with the switch the site prints at startup,
--ignore-certificate-errors-spki-list=<SHA-256 of the certificate's public
key> (services/network/ignore_errors_cert_verifier.cc: an allowlisted key
gives a clean verification result). Then open https://localhost:8765/.

The flow, with Chromium's names:
  1. Sign in (POST /login). The response sets an ordinary sign-in cookie
     (COOKIE_NAME, --plain-cookie-seconds) and asks for a device-bound session:
       Secure-Session-Registration: (ES256 RS256);path="/dbsc/register";challenge="..."
     A browser without DBSC, or without usable security hardware, keeps the
     ordinary session (scenario #no-security-hardware).
  2. Registration (POST /dbsc/register). The browser sends
       Secure-Session-Response: <JWS>
     header {"alg": "ES256" | "RS256", "typ": "dbsc+jwt", "jwk": {...}},
     payload {"jti": <the challenge>[, "aud": <endpoint URL>]}, signed with
     the new device key. The site checks the challenge and the signature with
     that key, records a valid proof (#session-registered-with-a-test-site),
     replaces the sign-in cookie with a short-lived one (--cookie-seconds),
     and answers the session configuration JSON plus
       Secure-Session-Challenge: "<next challenge>";id="<session id>"
  3. Refresh (POST /dbsc/refresh). When the short-lived cookie is missing or
     expired, the browser holds the request and sends
       Sec-Secure-Session-Id: <session id>
       Secure-Session-Response: <JWS of the cached challenge, no jwk>
     Without a proof the site answers 403 with a new Secure-Session-Challenge;
     the browser signs it and retries. A valid proof gets a new cookie. A
     proof that does not verify with the registered key, or more than
     MISSING_PROOF_LIMIT requests in a row without one, ends the session:
     401, and every cookie of the session stops working.
  4. Asking for proof (GET /ask-for-proof). Revokes the session's cookie,
     deletes it, and redirects to /protected?proof_for=<session id>. The
     device that holds the key refreshes on the way and the page opens. A
     profile that only has a copy of the cookie cannot, and the site ends the
     session (#copied-cookie-used-elsewhere).
  /protected  answers 200 only with a valid cookie of a live session.
  /status     the sessions and the event log, as JSON (never cookie values).
  /logout     signs out.

Header and JSON names, as read in the Chromium 156 checkout
(~/vb-chromium/src, 156.0.8078.149):
  net/device_bound_sessions/registration_fetcher_param.cc
      "Secure-Session-Registration"; inner list of ES256 / RS256 tokens;
      parameters path, challenge, authorization (also provider_*, aik_required)
  net/device_bound_sessions/registration_fetcher.cc
      "Secure-Session-Response" (the JWS), "Sec-Secure-Session-Id" (refresh
      only); POST without a body; a 403 means "challenge needed"; other 4xx
      end a refresh's session (session_error.cc kPersistentHttpError ->
      DeletionReason::kRefreshFatalError); an empty 200 refresh body means
      "no configuration change"; a registration without challenge or
      authorization sends no JWS at all, so this site always sends a challenge
  net/device_bound_sessions/session_binding_utils.cc
      JWS header alg, typ "dbsc+jwt", jwk; payload jti (the challenge),
      authorization, and aud only with the feature
      DeviceBoundSessionsIncludeAudienceClaim (off by default in
      net/base/features.cc); ES256 signatures raw r || s
  net/device_bound_sessions/jwk_utils.cc      JWK members kty, crv, x, y / n, e
  net/device_bound_sessions/session_challenge_param.cc
      "Secure-Session-Challenge": "<challenge>";id="<session id>"
  net/device_bound_sessions/session_json_utils.cc
      session_identifier, refresh_url, continue, scope {origin, include_site,
      scope_specification [{type include|exclude, domain, path}]},
      credentials [{type "cookie", name, attributes}],
      allowed_refresh_initiators
  net/device_bound_sessions/cookie_craving.cc
      credential attributes may only be domain, path, secure, httponly,
      samesite, and must match the Set-Cookie line
  net/device_bound_sessions/session_service_impl.cc
      "Secure-Session-Skipped" request header; proactive refresh when a bound
      cookie has 120 s or less left; at most 6 signatures per site per 9
      minutes. A --cookie-seconds of 120 or less therefore refreshes on every
      request and soon runs out of signatures: keep the default for 7.6.
  net/base/features.cc  kDeviceBoundSessions is enabled by default on Windows
      and macOS, disabled elsewhere. Linux has no hardware key provider
      (crypto/unexportable_key.cc); a Linux build can still talk to this site
      with --enable-features=DeviceBoundSessions,
      EnableBoundSessionCredentialsSoftwareKeysForManualTesting (software
      keys, components/unexportable_keys/features.cc): a protocol check, not
      the spec's scenarios.
  net/url_request/url_request_http_job.cc  DBSC headers need valid TLS (above).

The site cannot tell whether the browser's key lives in security hardware: a
JWK looks the same either way. Task 7.6 checks that on the client.

Exit status: 0 when stopped with Ctrl-C, 2 when it could not start.
"""

from __future__ import annotations

import argparse
import base64
import datetime as dt
import hashlib
import html
import json
import secrets
import ssl
import sys
import threading
import time
from dataclasses import dataclass, field
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

sys.path.insert(0, str(Path(__file__).resolve().parent))
from dbsc_crypto import JwsError, PublicKey, decode_jws, public_key_from_jwk  # noqa: E402

REGISTRATION_HEADER = "Secure-Session-Registration"
CHALLENGE_HEADER = "Secure-Session-Challenge"
RESPONSE_HEADER = "Secure-Session-Response"
SESSION_ID_HEADER = "Sec-Secure-Session-Id"
SKIPPED_HEADER = "Secure-Session-Skipped"
JWT_TYPE = "dbsc+jwt"
SUPPORTED_ALGS = ("ES256", "RS256")

COOKIE_NAME = "vb_auth"
REGISTER_PATH = "/dbsc/register"
REFRESH_PATH = "/dbsc/refresh"
MISSING_PROOF_LIMIT = 3        # refresh requests in a row without a proof
ROTATION_GRACE_SECONDS = 10    # a replaced cookie still works this long
CHALLENGE_SECONDS = 3600       # a challenge older than this gets a new one


@dataclass
class Reply:
    status: int
    body: bytes = b""
    content_type: str = "text/html; charset=utf-8"
    headers: list[tuple[str, str]] = field(default_factory=list)


@dataclass
class Token:
    session_id: str
    kind: str                       # "ordinary" or "bound"
    expires_at: float
    revoked_at: float | None = None


@dataclass
class Session:
    id: str
    user: str
    created: float
    state: str = "ordinary"         # "ordinary", "bound" or "ended"
    key: PublicKey | None = None
    challenge: str | None = None
    challenge_issued: float = 0.0
    registered_at: float | None = None
    refreshes: int = 0
    missing_proofs: int = 0
    last_refresh_at: float | None = None
    proof_requested_at: float | None = None
    ended_at: float | None = None
    ended_reason: str | None = None

    def summary(self) -> dict:
        return {"id": self.id, "user": self.user, "state": self.state,
                "device_bound": self.key is not None,
                "alg": self.key.alg if self.key else None,
                "key_thumbprint": self.key.thumbprint() if self.key else None,
                "created": iso(self.created), "registered_at": iso(self.registered_at),
                "refreshes": self.refreshes, "last_refresh_at": iso(self.last_refresh_at),
                "proof_requested_at": iso(self.proof_requested_at),
                "ended_at": iso(self.ended_at), "ended_reason": self.ended_reason}


def iso(seconds: float | None) -> str | None:
    if seconds is None:
        return None
    return dt.datetime.fromtimestamp(seconds, dt.timezone.utc).isoformat(timespec="seconds")


def sf_string(value: str) -> str:
    """A structured-field string (RFC 8941 section 3.3.3)."""
    if any(ord(c) < 0x20 or ord(c) > 0x7E for c in value):
        raise ValueError("structured-field strings are printable ASCII")
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def unquote_session_id(value: str) -> str:
    """Chromium 156 sends Sec-Secure-Session-Id unquoted; the W3C draft quotes
    it. Accept both."""
    value = value.strip()
    if len(value) >= 2 and value[0] == value[-1] == '"':
        value = value[1:-1].replace('\\"', '"').replace("\\\\", "\\")
    return value


class DbscSite:
    """The site's state and logic, independent of HTTP. Thread-safe."""

    def __init__(self, *, cookie_seconds: int = 600, plain_cookie_seconds: int = 3600,
                 algs: tuple[str, ...] = SUPPORTED_ALGS, secure_cookies: bool = False,
                 clock=time.time, log_path: Path | None = None) -> None:
        unknown = set(algs) - set(SUPPORTED_ALGS)
        if unknown or not algs:
            raise ValueError(f"algorithms must be among {SUPPORTED_ALGS}")
        self.cookie_seconds = cookie_seconds
        self.plain_cookie_seconds = plain_cookie_seconds
        self.algs = tuple(algs)
        self.clock = clock
        self.log_path = log_path
        self.cookie_attributes = ("Path=/; HttpOnly; SameSite=Lax"
                                  + ("; Secure" if secure_cookies else ""))
        self.sessions: dict[str, Session] = {}
        self.tokens: dict[str, Token] = {}
        self.pending_registrations: dict[str, tuple[str, float]] = {}  # challenge -> (id, time)
        self.events: list[dict] = []
        self.lock = threading.RLock()

    # --- helpers -------------------------------------------------------------

    def event(self, kind: str, session: Session | None = None, **fields) -> None:
        entry = {"time": iso(self.clock()), "event": kind,
                 "session": session.id if session else None, **fields}
        self.events.append(entry)
        if self.log_path:
            with self.log_path.open("a", encoding="utf-8") as log:
                log.write(json.dumps(entry) + "\n")

    def set_cookie(self, token: str, seconds: int) -> tuple[str, str]:
        return ("Set-Cookie", f"{COOKIE_NAME}={token}; Max-Age={seconds}; "
                              f"{self.cookie_attributes}")

    def delete_cookie(self) -> tuple[str, str]:
        return ("Set-Cookie", f"{COOKIE_NAME}=; Max-Age=0; {self.cookie_attributes}")

    def new_token(self, session: Session, kind: str, seconds: int) -> str:
        token = secrets.token_urlsafe(24)
        self.tokens[token] = Token(session.id, kind, self.clock() + seconds)
        return token

    def revoke_tokens(self, session: Session, at: float) -> None:
        for token in self.tokens.values():
            if token.session_id == session.id and (token.revoked_at is None
                                                   or token.revoked_at > at):
                token.revoked_at = at

    def new_challenge(self, session: Session) -> str:
        session.challenge = secrets.token_urlsafe(24)
        session.challenge_issued = self.clock()
        return session.challenge

    def challenge_header(self, session: Session) -> tuple[str, str]:
        return (CHALLENGE_HEADER,
                f"{sf_string(self.new_challenge(session))};id={sf_string(session.id)}")

    def session_config(self, session: Session) -> bytes:
        config = {
            "session_identifier": session.id,
            "refresh_url": REFRESH_PATH,
            "scope": {
                "include_site": False,
                "scope_specification": [
                    {"type": "exclude", "domain": "*", "path": "/status"},
                    {"type": "exclude", "domain": "*", "path": "/favicon.ico"},
                ],
            },
            "credentials": [{"type": "cookie", "name": COOKIE_NAME,
                             "attributes": self.cookie_attributes}],
        }
        return json.dumps(config).encode()

    def end(self, session: Session, reason: str) -> None:
        if session.state == "ended":
            return
        session.state = "ended"
        session.ended_at = self.clock()
        session.ended_reason = reason
        self.revoke_tokens(session, session.ended_at)
        self.event("session_ended", session, reason=reason)

    def token_session(self, token: str | None) -> tuple[Token | None, Session | None, bool]:
        """The cookie's token record, its session, and whether it is valid now."""
        record = self.tokens.get(token) if token else None
        session = self.sessions.get(record.session_id) if record else None
        now = self.clock()
        valid = bool(record and session and session.state != "ended"
                     and now < record.expires_at
                     and (record.revoked_at is None or now < record.revoked_at))
        return record, session, valid

    def failure(self, status: int, kind: str, session: Session | None, reason: str,
                end_reason: str | None = None, refresh_of: str | None = None) -> Reply:
        self.event(kind, session, reason=reason)
        if session and end_reason:
            self.end(session, end_reason)
        body = {"error": reason}
        if refresh_of:
            # Chromium ends the session on any 4xx refresh answer but 403
            # (session_error.cc); the body also says so in the configuration's
            # own words (session_json_utils.cc, "continue": false).
            body = {"session_identifier": refresh_of, "continue": False, "error": reason}
        return Reply(status, json.dumps(body).encode(), "application/json")

    # --- endpoints -------------------------------------------------------------

    def sign_in(self, user: str) -> Reply:
        with self.lock:
            session = Session(secrets.token_urlsafe(12), user or "tester", self.clock())
            self.sessions[session.id] = session
            token = self.new_token(session, "ordinary", self.plain_cookie_seconds)
            challenge = secrets.token_urlsafe(24)
            self.pending_registrations[challenge] = (session.id, self.clock())
            registration = (f"({' '.join(self.algs)});path={sf_string(REGISTER_PATH)};"
                            f"challenge={sf_string(challenge)}")
            self.event("signed_in", session, user=session.user)
            return Reply(200, page("Signed in", f"""
<p>Signed in as <b>{html.escape(session.user)}</b>, session <code>{session.id}</code>.</p>
<p>The site asked the browser for a device-bound session. Open the
<a href="/protected">protected page</a> to see whether it registered.</p>"""),
                         headers=[self.set_cookie(token, self.plain_cookie_seconds),
                                  (REGISTRATION_HEADER, registration)])

    def register(self, jws_text: str | None, endpoint_url: str) -> Reply:
        with self.lock:
            if not jws_text:
                return self.failure(400, "registration_failed", None,
                                    f"no {RESPONSE_HEADER} header")
            try:
                jws = decode_jws(jws_text)
                alg = jws.header.get("alg")
                if alg not in self.algs:
                    raise JwsError(f"algorithm {alg!r} not offered")
                if jws.header.get("typ") != JWT_TYPE:
                    raise JwsError(f"typ is not {JWT_TYPE}")
                key = public_key_from_jwk(jws.header.get("jwk"), alg)
            except JwsError as error:
                return self.failure(400, "registration_failed", None, str(error))
            challenge = jws.payload.get("jti")
            pending = (self.pending_registrations.pop(challenge, None)
                       if isinstance(challenge, str) else None)   # single use
            session = self.sessions.get(pending[0]) if pending else None
            if not pending or self.clock() - pending[1] > CHALLENGE_SECONDS:
                return self.failure(400, "registration_failed", session,
                                    "unknown, used or expired challenge")
            if session is None or session.state != "ordinary":
                return self.failure(400, "registration_failed", session,
                                    "the sign-in is not waiting for registration")
            if "aud" in jws.payload and jws.payload["aud"] != endpoint_url:
                return self.failure(400, "registration_failed", session,
                                    "aud is not this endpoint")
            if not key.verify(jws.signing_input, jws.signature):
                return self.failure(400, "registration_failed", session,
                                    "signature does not verify with the jwk")
            session.state = "bound"
            session.key = key
            session.registered_at = self.clock()
            self.revoke_tokens(session, session.registered_at)   # the sign-in cookie
            token = self.new_token(session, "bound", self.cookie_seconds)
            self.event("registered", session, proof="valid", alg=key.alg,
                       key_thumbprint=key.thumbprint())
            return Reply(200, self.session_config(session), "application/json",
                         [self.set_cookie(token, self.cookie_seconds),
                          self.challenge_header(session)])

    def refresh(self, session_id: str | None, jws_text: str | None,
                endpoint_url: str) -> Reply:
        with self.lock:
            if not session_id:
                return self.failure(400, "refresh_failed", None,
                                    f"no {SESSION_ID_HEADER} header")
            session = self.sessions.get(session_id)
            if session is None:
                return self.failure(401, "refresh_failed", None, "unknown session",
                                    refresh_of=session_id)
            if session.state != "bound":
                return self.failure(401, "refresh_failed", session,
                                    f"session is {session.state}, not device-bound",
                                    refresh_of=session_id)
            if not jws_text:
                session.missing_proofs += 1
                if session.missing_proofs > MISSING_PROOF_LIMIT:
                    return self.failure(
                        401, "proof_missing", session,
                        f"{session.missing_proofs} refresh requests in a row without a proof",
                        end_reason="no proof of the device key after repeated challenges",
                        refresh_of=session_id)
                self.event("challenge_issued", session, reason="refresh without a proof")
                return Reply(403, b"", "text/plain", [self.challenge_header(session)])
            try:
                jws = decode_jws(jws_text)
                if jws.header.get("alg") != session.key.alg:
                    raise JwsError("algorithm differs from the registered key's")
                if jws.header.get("typ") != JWT_TYPE:
                    raise JwsError(f"typ is not {JWT_TYPE}")
                if ("jwk" in jws.header and public_key_from_jwk(
                        jws.header["jwk"], session.key.alg).jwk != session.key.jwk):
                    raise JwsError("the token names a different key")
                if not session.key.verify(jws.signing_input, jws.signature):
                    raise JwsError("signature does not verify with the registered key")
                if "aud" in jws.payload and jws.payload["aud"] != endpoint_url:
                    raise JwsError("aud is not this endpoint")
            except JwsError as error:
                return self.failure(401, "proof_failed", session, str(error),
                                    end_reason=f"failed proof: {error}", refresh_of=session_id)
            fresh = (jws.payload.get("jti") == session.challenge
                     and self.clock() - session.challenge_issued <= CHALLENGE_SECONDS)
            if not fresh:
                # Signed with the right key, but not over the current challenge.
                self.event("challenge_issued", session, reason="stale challenge")
                return Reply(403, b"", "text/plain", [self.challenge_header(session)])
            now = self.clock()
            session.missing_proofs = 0
            session.refreshes += 1
            session.last_refresh_at = now
            self.revoke_tokens(session, now + ROTATION_GRACE_SECONDS)
            token = self.new_token(session, "bound", self.cookie_seconds)
            self.event("refreshed", session, proof="valid", refreshes=session.refreshes)
            return Reply(200, self.session_config(session), "application/json",
                         [self.set_cookie(token, self.cookie_seconds),
                          self.challenge_header(session)])

    def protected(self, token: str | None, proof_for: str | None,
                  skipped: str | None = None) -> Reply:
        with self.lock:
            if skipped:
                self.event("browser_skipped_refresh", None, header=skipped[:200])
            record, session, valid = self.token_session(token)
            if valid:
                if (proof_for == session.id and session.proof_requested_at is not None
                        and (session.last_refresh_at or 0) >= session.proof_requested_at):
                    self.event("asked_proof_valid", session)
                    session.proof_requested_at = None
                kind = "device-bound" if session.state == "bound" else "ordinary"
                self.event("protected_ok", session, session_kind=kind)
                detail = (f"device-bound ({session.key.alg}, key "
                          f"<code>{session.key.thumbprint()}</code>, "
                          f"{session.refreshes} refreshes)" if session.key else
                          "an ordinary session: the browser did not register a "
                          "device-bound session")
                return Reply(200, page("Protected page", f"""
<p id="result" data-result="ok">Signed in as <b>{html.escape(session.user)}</b>.</p>
<p>Session <code>{session.id}</code> is {detail}.</p>"""))
            asked = self.sessions.get(proof_for) if proof_for else None
            if asked and asked.state == "bound" and asked.proof_requested_at is not None:
                self.end(asked, "no proof after the site asked for one: the cookie was "
                                "used without the device's key")
            reason = ("no cookie" if record is None else
                      "session ended" if session is None or session.state == "ended" else
                      "cookie expired or replaced")
            self.event("protected_rejected", session, reason=reason)
            return Reply(401, page("Not signed in", f"""
<p id="result" data-result="rejected">Rejected: {reason}.</p>
<p><a href="/login">Sign in</a></p>"""))

    def ask_for_proof(self, token: str | None) -> Reply:
        with self.lock:
            _, session, valid = self.token_session(token)
            if not valid:
                return self.protected(token, None)
            if session.state == "ordinary":
                self.event("proof_not_possible", session, reason="ordinary session")
                return Reply(200, page("Ordinary session", """
<p>This session is not device-bound, so there is nothing to prove.</p>"""))
            now = self.clock()
            session.proof_requested_at = now
            self.revoke_tokens(session, now)
            self.event("proof_requested", session)
            return Reply(303, b"", headers=[self.delete_cookie(),
                                            ("Location", f"/protected?proof_for={session.id}")])

    def sign_out(self, token: str | None) -> Reply:
        with self.lock:
            _, session, valid = self.token_session(token)
            if valid:
                self.end(session, "signed out")
            return Reply(200, page("Signed out", '<p><a href="/login">Sign in</a></p>'),
                         headers=[self.delete_cookie()])

    def status(self) -> dict:
        with self.lock:
            return {"sessions": [s.summary() for s in self.sessions.values()],
                    "events": list(self.events)}


def page(title: str, body: str) -> bytes:
    return f"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>{html.escape(title)} - DBSC test site</title>
</head><body><h1>{html.escape(title)}</h1>{body}
<p><a href="/">Home</a> | <a href="/protected">Protected page</a> |
<a href="/ask-for-proof">Ask for proof</a> | <a href="/status">Status</a> |
<a href="/logout">Sign out</a></p></body></html>
""".encode()


HOME = """
<p>A local test site for device-bound sessions (VietBrowser task 7.6).</p>
<form method="post" action="/login">
  <label>User <input name="user" value="tester"></label>
  <button type="submit">Sign in</button>
</form>
<ol>
  <li>Sign in, then open the protected page: it says whether the session is
      device-bound. /status shows the recorded proofs.</li>
  <li>Copied cookie: copy the <code>vb_auth</code> cookie into another profile,
      there open <a href="/ask-for-proof">Ask for proof</a>. The site ends the
      session. On the original device the same link refreshes and opens.</li>
  <li>Without security hardware the protected page says "an ordinary session"
      and shows no error.</li>
</ol>
"""


class Handler(BaseHTTPRequestHandler):
    server_version = "VietBrowserDbscTestSite/1"
    site: DbscSite        # set on the subclass made by make_server
    scheme = "http"
    timeout = 30          # an idle connection is closed after this many seconds

    def handle(self) -> None:
        # The TLS handshake runs here, in the connection's own thread, so that a
        # slow or idle client cannot hold up the accept loop.
        if isinstance(self.connection, ssl.SSLSocket):
            try:
                self.connection.do_handshake()
            except (ssl.SSLError, OSError):
                return
        super().handle()

    def cookie(self) -> str | None:
        for part in self.headers.get("Cookie", "").split(";"):
            name, _, value = part.strip().partition("=")
            if name == COOKIE_NAME and value:
                return value
        return None

    def endpoint_url(self) -> str:
        host = self.headers.get("Host", f"{self.server.server_address[0]}:"
                                        f"{self.server.server_address[1]}")
        return f"{self.scheme}://{host}{urlsplit(self.path).path}"

    def send(self, reply: Reply) -> None:
        self.send_response(reply.status)
        for name, value in reply.headers:
            self.send_header(name, value)
        self.send_header("Content-Type", reply.content_type)
        self.send_header("Content-Length", str(len(reply.body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(reply.body)

    def do_GET(self) -> None:  # noqa: N802
        url = urlsplit(self.path)
        query = parse_qs(url.query)
        if url.path == "/":
            self.send(Reply(200, page("DBSC test site", HOME)))
        elif url.path == "/login":
            self.send(Reply(200, page("Sign in", HOME)))
        elif url.path == "/protected":
            self.send(self.site.protected(self.cookie(), query.get("proof_for", [None])[0],
                                          self.headers.get(SKIPPED_HEADER)))
        elif url.path == "/ask-for-proof":
            self.send(self.site.ask_for_proof(self.cookie()))
        elif url.path == "/logout":
            self.send(self.site.sign_out(self.cookie()))
        elif url.path == "/status":
            self.send(Reply(200, json.dumps(self.site.status(), indent=2).encode(),
                            "application/json"))
        elif url.path == "/favicon.ico":
            self.send(Reply(204, b"", "image/x-icon"))
        else:
            self.send(Reply(404, page("Not found", "")))

    def do_POST(self) -> None:  # noqa: N802
        length = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(length) if length else b""
        path = urlsplit(self.path).path
        if path == "/login":
            user = parse_qs(body.decode("utf-8", "replace")).get("user", ["tester"])[0]
            self.send(self.site.sign_in(user[:64]))
        elif path == REGISTER_PATH:
            self.send(self.site.register(self.headers.get(RESPONSE_HEADER),
                                         self.endpoint_url()))
        elif path == REFRESH_PATH:
            session_id = self.headers.get(SESSION_ID_HEADER)
            self.send(self.site.refresh(unquote_session_id(session_id) if session_id else None,
                                        self.headers.get(RESPONSE_HEADER),
                                        self.endpoint_url()))
        else:
            self.send(Reply(404, page("Not found", "")))

    def log_message(self, format: str, *args) -> None:  # noqa: A002
        sys.stderr.write(f"{self.address_string()} {format % args}\n")


class TlsServer(ThreadingHTTPServer):
    tls_context: ssl.SSLContext | None = None

    def get_request(self):
        connection, address = self.socket.accept()
        if self.tls_context:
            connection = self.tls_context.wrap_socket(connection, server_side=True,
                                                      do_handshake_on_connect=False)
        return connection, address


def make_server(site: DbscSite, host: str, port: int, tls_cert: Path | None = None,
                tls_key: Path | None = None, quiet: bool = False) -> TlsServer:
    attributes = {"site": site, "scheme": "https" if tls_cert else "http"}
    if quiet:
        attributes["log_message"] = lambda self, *args: None
    handler = type("SiteHandler", (Handler,), attributes)
    context = None
    if tls_cert:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(str(tls_cert), str(tls_key) if tls_key else None)
    server = TlsServer((host, port), handler)
    server.tls_context = context
    return server


def _der_element(data: bytes, offset: int) -> tuple[int, int, int]:
    """(tag, content start, end) of the DER element at offset."""
    if offset + 2 > len(data):
        raise ValueError("truncated certificate")
    tag, length, offset = data[offset], data[offset + 1], offset + 2
    if length & 0x80:
        count = length & 0x7F
        if not 1 <= count <= 4:
            raise ValueError("unsupported DER length")
        length, offset = int.from_bytes(data[offset:offset + count], "big"), offset + count
    if offset + length > len(data):
        raise ValueError("truncated certificate")
    return tag, offset, offset + length


def certificate_spki_sha256(cert_pem: Path) -> str:
    """Base64 SHA-256 of the first certificate's SubjectPublicKeyInfo: the
    value --ignore-certificate-errors-spki-list takes (RFC 5280 field order:
    [0] version, serialNumber, signature, issuer, validity, subject, SPKI)."""
    text = cert_pem.read_text(encoding="ascii")
    begin, end = "-----BEGIN CERTIFICATE-----", "-----END CERTIFICATE-----"
    if begin not in text or end not in text:
        raise ValueError(f"{cert_pem}: no PEM certificate")
    der = ssl.PEM_cert_to_DER_cert(text[text.index(begin):text.index(end) + len(end)])
    _, tbs_start, _ = _der_element(der, 0)            # Certificate
    _, offset, _ = _der_element(der, tbs_start)       # TBSCertificate
    tag, _, _ = _der_element(der, offset)
    index = 6 if tag == 0xA0 else 5
    for _ in range(index):
        offset = _der_element(der, offset)[2]
    tag, _, spki_end = _der_element(der, offset)
    if tag != 0x30:
        raise ValueError(f"{cert_pem}: unexpected certificate layout")
    return base64.b64encode(hashlib.sha256(der[offset:spki_end]).digest()).decode()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--cookie-seconds", type=int, default=600,
                        help="lifetime of the device-bound cookie (default 600)")
    parser.add_argument("--plain-cookie-seconds", type=int, default=3600,
                        help="lifetime of the sign-in cookie before registration")
    parser.add_argument("--algs", default=",".join(SUPPORTED_ALGS),
                        help="algorithms offered at registration (default ES256,RS256)")
    parser.add_argument("--tls-cert", type=Path, help="PEM certificate (needed by browsers)")
    parser.add_argument("--tls-key", type=Path, help="PEM private key of --tls-cert")
    parser.add_argument("--plain-http", action="store_true",
                        help="serve plain http: for scripted clients only, browsers then "
                             "ignore the device-bound session headers")
    parser.add_argument("--log", type=Path, help="append events to this JSON-lines file")
    args = parser.parse_args(argv)
    if not args.tls_cert and not args.plain_http:
        print("dbsc_test_site: give --tls-cert and --tls-key: Chromium ignores "
              "Secure-Session-* headers without valid TLS, even on localhost "
              "(or --plain-http for scripted clients)", file=sys.stderr)
        return 2
    try:
        site = DbscSite(cookie_seconds=args.cookie_seconds,
                        plain_cookie_seconds=args.plain_cookie_seconds,
                        algs=tuple(a.strip() for a in args.algs.split(",") if a.strip()),
                        secure_cookies=bool(args.tls_cert), log_path=args.log)
        spki = certificate_spki_sha256(args.tls_cert) if args.tls_cert else None
        server = make_server(site, args.host, args.port, args.tls_cert, args.tls_key)
    except (OSError, ValueError, ssl.SSLError) as error:
        print(f"dbsc_test_site: {error}", file=sys.stderr)
        return 2
    scheme = "https" if args.tls_cert else "http"
    shown = "localhost" if args.host in ("127.0.0.1", "::1") else args.host
    print(f"DBSC test site on {scheme}://{shown}:{server.server_address[1]}/ "
          f"(cookie {args.cookie_seconds} s, algorithms {', '.join(site.algs)})", flush=True)
    if spki:
        print(f"Trust {args.tls_cert} on the test machine, or start the browser with "
              f"--ignore-certificate-errors-spki-list={spki}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
