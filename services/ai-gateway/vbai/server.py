"""The model gateway's HTTP endpoints (add-ai-page-summary, design D4).

  GET  /v1/info      {"provider": "<display name>", "max_text_chars": N}
  POST /v1/summary   {"title", "text", "language": "vi", "truncated": bool}
                     -> {"points": [{"text", "sources": [...]}], "model",
                         "usage": {"input_tokens", "output_tokens"}}
                     or {"error": "<code>", "retry_after_seconds"?}

The browser sends no URL, and the gateway accepts no other field.

Logging policy (design D11, spec model-gateway "Nothing identifying is
logged"): no IP address, page text, title, summary or key is logged or
stored. The access log records the time, the endpoint, the status, the
request and answer sizes, the model, the token counts and the time taken.
Errors are logged by type only; socketserver's default error report, which
prints the client address, is replaced.

--test-mode uses the fake model (vbai.fake) and adds endpoints for tests:
  GET  /test/requests   every request received: path, headers (with the
                        headers a proxy uses for a client's address shown as
                        "[removed]") and body; never the client's address
  POST /test/reset      forget them, and reset the hourly count
Test mode reads no key file by default, and refuses to start if a key is
given to it, so it can never spend money.

Usage:
  python3 -m vbai.server [--bind 127.0.0.1] [--port 8766]
                         [--env-file ~/.config/vietbrowser-dev/ai.env]
                         [--test-mode]
"""
from __future__ import annotations

import argparse
import collections
import datetime as dt
import json
import os
import sys
import threading
import time
from dataclasses import dataclass, field
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

from . import config
from .fake import FakeModel
from .summary import Provider, ProviderError, Summary

DEFAULT_PORT = 8766
SUMMARY_FIELDS = frozenset({"title", "text", "language", "truncated"})
LANGUAGES = frozenset({"vi"})
MAX_TITLE_CHARS = 2_000
# A JSON body may escape every character (\uXXXX): 6 bytes each, plus room
# for the title and the other fields.
BODY_BYTES_PER_CHAR = 6
BODY_OVERHEAD = 32_768

ADDRESS_HEADERS = frozenset({
    "x-forwarded-for", "x-forwarded", "forwarded", "x-real-ip", "true-client-ip",
    "cf-connecting-ip", "x-client-ip", "x-cluster-client-ip", "fastly-client-ip"})

ERROR_STATUS = {
    "bad_request": 400, "too_large": 413, "rate_limited": 429,
    "provider_refused": 422, "no_summary": 422,
    "provider_auth": 502, "provider_unavailable": 502}


def now() -> str:
    return dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def describe_error(error: BaseException | None) -> str:
    """An error by type only: its message may carry request data."""
    return type(error).__name__ if error is not None else "unknown"


class HourlyLimit:
    """At most `limit` requests in any 3,600 seconds."""

    def __init__(self, limit: int, clock=time.monotonic) -> None:
        self.limit = limit
        self.clock = clock
        self.times: collections.deque[float] = collections.deque()
        self.lock = threading.Lock()

    def take(self) -> int:
        """0 if the request may go ahead (and is counted), else the seconds
        until it may."""
        with self.lock:
            now_ = self.clock()
            while self.times and now_ - self.times[0] >= 3600:
                self.times.popleft()
            if len(self.times) >= self.limit:
                return max(1, int(3600 - (now_ - self.times[0]) + 0.999))
            self.times.append(now_)
            return 0

    def reset(self) -> None:
        with self.lock:
            self.times.clear()


@dataclass
class Service:
    provider: Provider
    settings: config.Settings
    test_mode: bool = False
    limit: HourlyLimit = field(init=False)
    _requests: list = field(default_factory=list)
    _lock: threading.Lock = field(default_factory=threading.Lock)

    def __post_init__(self) -> None:
        self.limit = HourlyLimit(self.settings.max_requests_per_hour)

    def record(self, entry: dict) -> None:
        if self.test_mode:
            with self._lock:
                self._requests.append(entry)

    def requests(self) -> list:
        with self._lock:
            return list(self._requests)

    def reset(self) -> None:
        with self._lock:
            self._requests.clear()
        self.limit.reset()

    def max_body_bytes(self) -> int:
        return self.settings.max_text_chars * BODY_BYTES_PER_CHAR + BODY_OVERHEAD


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    server_version = "vbai"
    sys_version = ""
    service: Service  # set by make_server

    # --- Logging: no client address, no text ------------------------------

    def _log(self, status, size, extra: dict | None = None) -> None:
        extra = extra or {}
        parts = [now(), getattr(self, "command", "") or "-", self._endpoint_name(),
                 str(status), f"in={getattr(self, '_in_bytes', 0)}", f"out={size}"]
        for key in ("model", "input_tokens", "output_tokens", "error"):
            if key in extra:
                parts.append(f"{key}={extra[key]}")
        started = getattr(self, "_started", None)
        if started is not None:
            parts.append(f"ms={int((time.monotonic() - started) * 1000)}")
        sys.stderr.write(" ".join(parts) + "\n")

    def log_request(self, code="-", size="-") -> None:
        self._log(code, size)

    def log_message(self, format, *args) -> None:  # noqa: A002
        # BaseHTTPRequestHandler's default includes the client address.
        return

    def log_error(self, format, *args) -> None:  # noqa: A002
        code = args[0] if args and isinstance(args[0], int) else "-"
        self._log(f"error-{code}", 0)

    def _endpoint_name(self) -> str:
        path = urlsplit(getattr(self, "path", "") or "").path
        if path in ("/v1/info", "/v1/summary"):
            return path[len("/v1/"):]
        if path.startswith("/test/"):
            return "test" + path[len("/test"):]
        return "other"

    # --- Responses ----------------------------------------------------------

    def send_response(self, code, message=None) -> None:
        # Skip BaseHTTPRequestHandler's own log_request call; _send logs.
        self.send_response_only(code, message)
        self.send_header("Server", self.version_string())
        self.send_header("Date", self.date_time_string())

    def _json(self, status: int, value, log: dict | None = None,
              headers: dict | None = None) -> None:
        body = json.dumps(value, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        for name, header_value in (headers or {}).items():
            self.send_header(name, header_value)
        if self.close_connection:
            self.send_header("Connection", "close")
        self.end_headers()
        self._log(status, len(body), log)  # before the body: the line exists once answered
        if self.command != "HEAD":
            self.wfile.write(body)

    def _error(self, code: str, log: dict | None = None, retry_after: int = 0) -> None:
        value = {"error": code}
        headers = {}
        if retry_after:
            value["retry_after_seconds"] = retry_after
            headers["Retry-After"] = str(retry_after)
        self._json(ERROR_STATUS[code], value, dict(log or {}, error=code), headers)

    def _read_body(self) -> bytes | None:
        """The body, or None if it is over the limit (then the connection is
        closed without reading it)."""
        try:
            length = int(self.headers.get("Content-Length") or 0)
        except ValueError:
            length = -1
        if length < 0 or length > self.service.max_body_bytes():
            self.close_connection = True
            return None
        self._in_bytes = length
        return self.rfile.read(length) if length else b""

    def _record(self, body) -> None:
        if not self.service.test_mode:
            return
        headers = {name: ("[removed]" if name.lower() in ADDRESS_HEADERS else value)
                   for name, value in self.headers.items()}
        self.service.record({"method": self.command, "path": self.path,
                             "headers": headers, "body": body})

    # --- Endpoints ----------------------------------------------------------

    def _begin(self) -> None:
        # One handler serves every request of a kept-alive connection: nothing
        # from the previous request may reach this one's log line.
        self._started = time.monotonic()
        self._in_bytes = 0

    def do_GET(self) -> None:  # noqa: N802
        self._begin()
        path = urlsplit(self.path).path
        if path == "/v1/info":
            self._record(None)
            return self._json(200, {"provider": self.service.provider.display_name,
                                    "max_text_chars": self.service.settings.max_text_chars})
        if path == "/test/requests" and self.service.test_mode:
            return self._json(200, self.service.requests())
        self._json(404, {"error": "not_found"})

    def do_POST(self) -> None:  # noqa: N802
        self._begin()
        path = urlsplit(self.path).path
        if path == "/test/reset" and self.service.test_mode:
            self._read_body()
            self.service.reset()
            return self._json(200, {"ok": True})
        if path != "/v1/summary":
            self._read_body()
            return self._json(404, {"error": "not_found"})
        raw = self._read_body()
        if raw is None:
            self._record("[over the size limit, not read]")
            return self._error("too_large")
        try:
            request = json.loads(raw.decode("utf-8"))
        except (UnicodeDecodeError, ValueError):
            self._record("[not JSON]")
            return self._error("bad_request")
        self._record(request)
        self._summary(request)

    def _summary(self, request) -> None:
        if not isinstance(request, dict) or set(request) - SUMMARY_FIELDS:
            return self._error("bad_request")
        text, title = request.get("text"), request.get("title", "")
        language, truncated = request.get("language"), request.get("truncated", False)
        if (not isinstance(text, str) or not text.strip() or not isinstance(title, str)
                or len(title) > MAX_TITLE_CHARS or language not in LANGUAGES
                or not isinstance(truncated, bool)):
            return self._error("bad_request")
        if len(text) > self.service.settings.max_text_chars:
            return self._error("too_large")
        wait = self.service.limit.take()
        if wait:
            return self._error("rate_limited", retry_after=wait)
        provider = self.service.provider
        log = {"model": provider.model}
        try:
            summary: Summary = provider.summarize(
                title, text, language, self.service.settings.max_output_tokens)
        except ProviderError as error:
            return self._error(error.code, log)
        except Exception as error:  # noqa: BLE001 - logged by type only
            sys.stderr.write(f"{now()} summary error {describe_error(error)}\n")
            return self._error("provider_unavailable", log)
        log.update(model=summary.model, input_tokens=summary.input_tokens,
                   output_tokens=summary.output_tokens)
        self._json(200, summary.to_json(), log)


class GatewayHTTPServer(ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, request, client_address) -> None:
        # socketserver's default prints the client address and a traceback
        # with request data in it.
        sys.stderr.write(f"{now()} error {describe_error(sys.exc_info()[1])}\n")


def make_server(service: Service, bind: str = "127.0.0.1", port: int = 0) -> ThreadingHTTPServer:
    handler = type("BoundHandler", (Handler,), {"service": service})
    return GatewayHTTPServer((bind, port), handler)


def serve_in_thread(service: Service, bind: str = "127.0.0.1",
                    port: int = 0) -> tuple[ThreadingHTTPServer, threading.Thread]:
    server = make_server(service, bind, port)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    return server, thread


def build_service(env_file: Path | None, test_mode: bool,
                  environ: dict | None = None) -> Service:
    """Settings and provider for a run. Test mode reads only a key file given
    explicitly, and refuses one with a key, or a key in the environment
    (spec model-gateway, "Test mode with a real provider")."""
    environ = os.environ if environ is None else environ
    if test_mode:
        settings = config.load_settings(env_file)
        if settings.has_key or environ.get("ANTHROPIC_API_KEY"):
            raise config.ConfigError(
                "Test mode uses only the fake model: start it without a provider key "
                "(no ANTHROPIC_API_KEY in the key file or the environment).")
        return Service(provider=FakeModel(), settings=settings, test_mode=True)
    settings = config.load_settings(env_file if env_file else config.default_env_file())
    from .claude import ClaudeModel  # needs the anthropic package
    return Service(provider=ClaudeModel(settings), settings=settings)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT)
    parser.add_argument("--env-file", type=Path, default=None,
                        help=f"the key file (default: {config.DEFAULT_ENV_FILE} if it "
                             "exists; test mode reads none unless given)")
    parser.add_argument("--test-mode", action="store_true")
    args = parser.parse_args(argv)
    try:
        service = build_service(args.env_file, args.test_mode)
    except config.ConfigError as error:
        print(f"vbai: {error}", file=sys.stderr)
        return 2
    server = make_server(service, args.bind, args.port)
    mode = ("TEST MODE: fake model, request log on" if args.test_mode
            else f"provider {service.provider.display_name}")
    print(f"{now()} vbai listening on {args.bind}:{server.server_port}, {mode}, "
          f"model {service.provider.model}, settings from {service.settings.source}",
          file=sys.stderr, flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
