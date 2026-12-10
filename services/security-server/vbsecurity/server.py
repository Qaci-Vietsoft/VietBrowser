"""The security server's HTTP endpoints (add-scam-and-login-protection, D8).

  GET  /v4/threatListUpdates:fetch?$req=...   Safe Browsing v4 list updates
  GET  /v4/fullHashes:find?$req=...           full hashes for 4-byte prefixes
  GET  /breach/range/<5 hex>                  padded breach range answer
  GET  /health                                list sizes and freshness, the
                                              list builder's feeds and alert
                                              count; no client data
  GET  /help/safe-browsing?hl=vi|en           the help page a warning's "Learn
                                              more" opens (pages.py)
  GET  /report?url=...&hl=...                 the page a warning's "report a
  POST /report                                mistake" opens, and its form
  GET  /assets/<file>                         those pages' stylesheet, fonts,
                                              logo and font licence (pages.py)

With --feed, a list builder (builder.py) merges the feeds into the lists every
--rebuild-every seconds, applies the allowlist (--allow) and holds back any
feed update that lists a clean-set address (--clean), with an alert.

Logging policy (D8, and the owner's preliminary decision of 2026-12-10): no
IP address, browsing data, full URL, password or hash prefix is logged. The
access log records the time, the endpoint's name, the status and the size.
Errors are logged by type and code location only; socketserver's default
error report, which prints the client address, is replaced.

--test-mode adds endpoints for tests, and a request log of what each request
carried (the decoded request, its raw bytes, the headers), so that tests can check that
the browser sends nothing more. It never records IP addresses either: the
headers a proxy uses to pass on a client's address are recorded as
"[removed]". It must not run in production.

  POST /test/lists    {"threat_type": "SOCIAL_ENGINEERING", "entry_type": "URL",
                       "urls": [...], "scope": "site" | "page", "source": "..."}
  POST /test/allow    {"urls": [...], "scope": "site" | "page"}
  POST /test/breach   {"passwords": [...], "sha1": [...]}
  POST /test/config   {"minimum_wait_seconds": 60}
  POST /test/reset
  GET  /test/requests the request log, as JSON
  GET  /test/reports  the reports received through /report, as JSON

Usage:
  python3 -m vbsecurity.server [--bind 127.0.0.1] [--port 8443]
                               [--minimum-wait 1800] [--seed FILE] [--test-mode]
                               [--feed NAME=FILE ...] [--rebuild-every 900]
                               [--clean FILE] [--allow FILE]
"""
from __future__ import annotations

import argparse
import base64
import binascii
import datetime as dt
import json
import sys
import threading
import traceback
from dataclasses import dataclass, field
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from . import pages, proto, urlhash
from .breach import PREFIX_RE, BreachData
from .builder import DEFAULT_REBUILD_SECONDS, CleanSet, ListBuilder, address_hashes
from .feeds import FileFeed
from .lists import ListStore

# The client asks for an update after at most this long (spec
# phishing-protection, "Lists kept current": at least every 60 minutes).
DEFAULT_MINIMUM_WAIT = 30 * 60
NEGATIVE_CACHE_SECONDS = 300
MAX_REPORTS = 1000

# Headers that carry a client's address when the server runs behind a proxy.
ADDRESS_HEADERS = frozenset({
    "x-forwarded-for", "x-forwarded", "forwarded", "x-real-ip", "true-client-ip",
    "cf-connecting-ip", "x-client-ip", "x-cluster-client-ip", "fastly-client-ip"})


def now() -> str:
    return dt.datetime.now(dt.timezone.utc).isoformat(timespec="milliseconds")


def describe_error(error: BaseException | None) -> str:
    """An exception's type and where it was raised, without its message,
    which may carry request data."""
    if error is None:
        return "unknown"
    frames = traceback.extract_tb(error.__traceback__) if error.__traceback__ else []
    where = f" at {Path(frames[-1].filename).name}:{frames[-1].lineno}" if frames else ""
    return type(error).__name__ + where


@dataclass
class Service:
    lists: ListStore = field(default_factory=ListStore)
    breach: BreachData = field(default_factory=BreachData)
    minimum_wait_seconds: int = DEFAULT_MINIMUM_WAIT
    test_mode: bool = False
    started: str = field(default_factory=now)
    lists_updated: str = ""
    request_log: list[dict] = field(default_factory=list)
    _log_lock: threading.Lock = field(default_factory=threading.Lock)
    help_dir: Path = pages.DEFAULT_HELP_DIR
    # Reports from the report page: in memory only, never the sender's
    # address, forwarded nowhere (where they go is an open owner decision).
    reports: list[dict] = field(default_factory=list)
    builder: ListBuilder | None = None  # merges the feeds, if any

    def record(self, entry: dict) -> None:
        if not self.test_mode:
            return
        entry["time"] = now()
        with self._log_lock:
            self.request_log.append(entry)

    def requests(self) -> list[dict]:
        with self._log_lock:
            return list(self.request_log)

    def add_urls(self, threat_type: str, entry_type: str, urls, scope: str,
                 source: str) -> int:
        expressions = [urlhash.site_expression(u) if scope == "site"
                       else urlhash.page_expression(u) for u in urls]
        self.lists.add(proto.THREAT_TYPES[threat_type], proto.ENTRY_TYPES[entry_type],
                       [urlhash.full_hash(e) for e in expressions], source)
        self.lists_updated = now()
        return len(expressions)

    def allow_urls(self, urls) -> int:
        """Puts addresses on the allowlist: from the next update on, no list
        entry that would make the browser warn about one of them is served,
        and the list builder drops such entries before its clean-set check."""
        hashes = [h for url in urls for h in address_hashes(url)]
        self.lists.allow(hashes)
        self.lists_updated = now()
        return len(hashes)

    def listings(self, url: str) -> list[tuple[str, list[str]]]:
        """The lists that would make the browser warn about `url`, by threat
        type name, with their sources."""
        found: dict[str, set[str]] = {}
        for threat_type, _, sources in self.lists.listings(address_hashes(url)):
            found.setdefault(pages.threat_name(threat_type), set()).update(sources)
        return [(name, sorted(sources)) for name, sources in found.items()]

    def add_report(self, url: str, comment: str) -> None:
        with self._log_lock:
            self.reports.append({"time": now(), "url": url, "comment": comment})
            del self.reports[:-MAX_REPORTS]

    def health(self) -> dict:
        value = {"started": self.started, "lists_updated": self.lists_updated,
                 "lists": self.lists.sizes(), "breach_entries": self.breach.size(),
                 "reports": len(self.reports)}
        if self.builder is not None:
            value["builder"] = self.builder.status()
        return value

    def load_seed(self, seed: dict) -> None:
        for item in seed.get("lists", []):
            self.add_urls(item.get("threat_type", "SOCIAL_ENGINEERING"),
                          item.get("entry_type", "URL"), item.get("urls", []),
                          item.get("scope", "site"), item.get("source", "seed"))
        breach = seed.get("breach", {})
        for password in breach.get("passwords", []):
            self.breach.add_password(password, 1)
        for sha1 in breach.get("sha1", []):
            self.breach.add_hash(sha1, 1)
        if seed.get("allow"):
            self.allow_urls(seed["allow"])


def query_params(query: str) -> list[str]:
    """The names, not the values, of a request's query parameters (test log)."""
    return sorted(parse_qs(query, keep_blank_values=True))


def decode_request_param(query: str, body: bytes) -> bytes:
    """The serialized request: the "$req" query parameter (base64url, as
    Chromium sends it with GET and X-HTTP-Method-Override: POST), or a POST
    body."""
    params = parse_qs(query, keep_blank_values=True)
    if "$req" in params:
        text = params["$req"][0]
        text += "=" * (-len(text) % 4)
        return base64.urlsafe_b64decode(text)
    return body


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    server_version = "vbsecurity"
    sys_version = ""
    service: Service  # set by make_server

    # --- Logging: no client address, no query, no prefix ------------------------

    def log_request(self, code="-", size="-") -> None:
        endpoint = self._endpoint_name()
        sys.stderr.write(f"{now()} {self.command} {endpoint} {code} {size}\n")

    def log_message(self, format, *args) -> None:  # noqa: A002
        # BaseHTTPRequestHandler's default includes the client address.
        return

    def log_error(self, format, *args) -> None:  # noqa: A002
        # Called by send_error and on time-outs. The default message carries
        # the client address and request data: keep only the status code.
        code = args[0] if args and isinstance(args[0], int) else "-"
        sys.stderr.write(f"{now()} {getattr(self, 'command', '') or '-'} "
                         f"{self._endpoint_name()} error {code}\n")

    def _endpoint_name(self) -> str:
        path = urlsplit(getattr(self, "path", "") or "").path
        if path.startswith("/v4/threatListUpdates"):
            return "v4-update"
        if path.startswith("/v4/fullHashes"):
            return "v4-full-hashes"
        if path.startswith("/breach/range/"):
            return "breach-range"
        if path.startswith("/test/"):
            return "test" + path[len("/test"):]
        if path.startswith("/help/"):
            return "help"
        if path.startswith("/assets/"):
            return "assets"
        return path[1:] if path in ("/health", "/report") else "other"

    # --- Responses ----------------------------------------------------------

    def _send(self, status: int, body: bytes, content_type: str,
              headers: dict | None = None, cache_control: str = "no-store") -> None:
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", cache_control)
        for name, value in (headers or {}).items():
            self.send_header(name, value)
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)
        self.log_request(status, len(body))

    def send_response(self, code, message=None) -> None:
        # Skip BaseHTTPRequestHandler's own log_request call; _send logs.
        self.send_response_only(code, message)
        self.send_header("Server", self.version_string())
        self.send_header("Date", self.date_time_string())

    def _json(self, status: int, value) -> None:
        self._send(status, json.dumps(value, ensure_ascii=False).encode(),
                   "application/json; charset=utf-8")

    def _html(self, status: int, body: bytes) -> None:
        self._send(status, body, "text/html; charset=utf-8", pages.PAGE_HEADERS)

    def _body(self) -> bytes:
        length = int(self.headers.get("Content-Length") or 0)
        if length < 0:  # read(-1) would wait for the client to close
            raise ValueError("negative Content-Length")
        if length > pages.MAX_FORM_BYTES and urlsplit(self.path).path == "/report":
            raise ValueError("report too large")
        return self.rfile.read(length) if length else b""

    def _headers_for_log(self) -> dict:
        return {k: "[removed]" if k.lower() in ADDRESS_HEADERS else v
                for k, v in self.headers.items()}

    # --- Endpoints ------------------------------------------------------------

    def do_GET(self) -> None:  # noqa: N802
        self._dispatch()

    def do_POST(self) -> None:  # noqa: N802
        self._dispatch(read_body=True)

    def _dispatch(self, read_body: bool = False) -> None:
        parts = urlsplit(self.path)
        path = parts.path
        try:
            body = self._body() if read_body else b""
            if path == "/v4/threatListUpdates:fetch":
                return self._update(parts.query, body)
            if path == "/v4/fullHashes:find":
                return self._full_hashes(parts.query, body)
            if path.startswith("/breach/range/"):
                return self._breach(path[len("/breach/range/"):])
            if path == "/health":
                return self._json(200, self.service.health())
            if path.startswith("/help/") and self.command == "GET":
                return self._help(path[len("/help/"):], parts.query)
            if path.startswith("/assets/") and self.command == "GET":
                return self._asset(path[len("/assets/"):])
            if path == "/report":
                return (self._report_form(body) if self.command == "POST"
                        else self._report_page(parts.query))
            if path.startswith("/test/") and self.service.test_mode:
                return self._test(path, body)
        except (proto.DecodeError, binascii.Error, ValueError, KeyError) as error:
            self.service.record({"endpoint": "bad-request", "path": path,
                                 "error": str(error)})
            return self._json(400, {"error": "bad request"})
        except Exception as error:  # unexpected: answer, and log where, not what
            sys.stderr.write(f"{now()} {self.command} {self._endpoint_name()} "
                             f"error {describe_error(error)}\n")
            self.service.record({"endpoint": "error", "path": path,
                                 "error": type(error).__name__})
            return self._json(500, {"error": "server error"})
        self.service.record({"endpoint": "other", "path": path,
                             "headers": self._headers_for_log()})
        self._json(404, {"error": "not found"})

    def _update(self, query: str, body: bytes) -> None:
        raw = decode_request_param(query, body)
        request = proto.parse_update_request(raw)
        self.service.record({
            "endpoint": "update",
            "raw": base64.b64encode(raw).decode(),
            "client": [request.client_id, request.client_version],
            "lists": [{"threat_type": l.threat_type, "platform_type": l.platform_type,
                       "threat_entry_type": l.threat_entry_type,
                       "state": l.state.hex()} for l in request.lists],
            "query_length": len(query),
            "query_params": query_params(query),
            "headers": self._headers_for_log()})
        answer = self.service.lists.update_response(request,
                                                    self.service.minimum_wait_seconds)
        self._send(200, answer, "application/x-protobuf")

    def _full_hashes(self, query: str, body: bytes) -> None:
        raw = decode_request_param(query, body)
        request = proto.parse_full_hash_request(raw)
        self.service.record({
            "endpoint": "full_hash",
            "raw": base64.b64encode(raw).decode(),
            "prefixes": [p.hex() for p in request.prefixes],
            "prefix_sizes": [len(p) for p in request.prefixes],
            "urls": request.urls,
            "threat_types": request.threat_types,
            "platform_types": request.platform_types,
            "client_states": len(request.client_states),
            "query_length": len(query),
            "query_params": query_params(query),
            "headers": self._headers_for_log()})
        matches = self.service.lists.matches(request)
        self._send(200, proto.full_hash_response(matches, 0, NEGATIVE_CACHE_SECONDS),
                   "application/x-protobuf")

    def _breach(self, prefix: str) -> None:
        if not PREFIX_RE.match(prefix):
            raise ValueError("bad prefix")
        pad = (self.headers.get("Add-Padding") or "").lower() == "true"
        self.service.record({"endpoint": "breach", "prefix": prefix, "padding": pad,
                             "headers": self._headers_for_log()})
        answer = self.service.breach.range_answer(prefix, pad)
        self._send(200, answer.encode("ascii"), "text/plain; charset=utf-8")

    # --- The pages a warning links to (task 4.4) ----------------------------------

    def _help(self, name: str, query: str) -> None:
        hl = parse_qs(query).get("hl", [""])[0]
        self.service.record({"endpoint": "help", "path": "/help/" + name, "hl": hl,
                             "headers": self._headers_for_log()})
        status, body = pages.help_page(name, hl, self.service.help_dir)
        self._html(status, body)

    def _asset(self, file: str) -> None:
        self.service.record({"endpoint": "asset", "path": "/assets/" + file})
        found = pages.asset(file)
        if found is None:
            return self._json(404, {"error": "not found"})
        body, content_type, cache = found
        self._send(200, body, content_type, pages.ASSET_HEADERS, cache)

    def _report_page(self, query: str) -> None:
        params = parse_qs(query)
        hl = params.get("hl", [""])[0]
        url = pages.reported_address(params.get("url", [""])[0])
        self.service.record({"endpoint": "report-page", "path": "/report", "url": url,
                             "hl": hl, "query_params": query_params(query),
                             "headers": self._headers_for_log()})
        self._html(200, pages.report_page(url, hl, self.service.listings(url) if url else []))

    def _report_form(self, body: bytes) -> None:
        form = parse_qs(body.decode("utf-8", "replace"))
        hl = form.get("hl", [""])[0]
        url = pages.reported_address(form.get("url", [""])[0])
        comment = form.get("comment", [""])[0][:pages.MAX_COMMENT]
        if url:
            self.service.add_report(url, comment)
        self.service.record({"endpoint": "report", "path": "/report", "url": url,
                             "comment_length": len(comment),
                             "headers": self._headers_for_log()})
        self._html(200 if url else 400, pages.report_received_page(hl, bool(url)))

    def _test(self, path: str, body: bytes) -> None:
        data = json.loads(body or b"{}")
        if path == "/test/lists":
            count = self.service.add_urls(data.get("threat_type", "SOCIAL_ENGINEERING"),
                                          data.get("entry_type", "URL"), data["urls"],
                                          data.get("scope", "site"),
                                          data.get("source", "test"))
            return self._json(200, {"added": count})
        if path == "/test/allow":
            exprs = [urlhash.site_expression(u) if data.get("scope", "site") == "site"
                     else urlhash.page_expression(u) for u in data["urls"]]
            self.service.lists.allow(urlhash.full_hash(e) for e in exprs)
            self.service.lists_updated = now()
            return self._json(200, {"allowed": len(exprs)})
        if path == "/test/breach":
            for password in data.get("passwords", []):
                self.service.breach.add_password(password, 3)
            for sha1 in data.get("sha1", []):
                self.service.breach.add_hash(sha1, 3)
            return self._json(200, {"entries": self.service.breach.size()})
        if path == "/test/config":
            if "minimum_wait_seconds" in data:
                self.service.minimum_wait_seconds = int(data["minimum_wait_seconds"])
            return self._json(200, {"minimum_wait_seconds":
                                    self.service.minimum_wait_seconds})
        if path == "/test/reset":
            self.service.lists.clear()
            self.service.breach.clear()
            with self.service._log_lock:
                self.service.request_log.clear()
            return self._json(200, {})
        if path == "/test/reports":
            with self.service._log_lock:
                return self._json(200, list(self.service.reports))
        if path == "/test/requests":
            return self._json(200, self.service.requests())
        self._json(404, {"error": "not found"})


class SecurityHTTPServer(ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, request, client_address) -> None:
        # socketserver's default prints the client address and a traceback
        # with request data in it.
        sys.stderr.write(f"{now()} error {describe_error(sys.exc_info()[1])}\n")


def make_server(service: Service, bind: str = "127.0.0.1", port: int = 0) -> ThreadingHTTPServer:
    handler = type("BoundHandler", (Handler,), {"service": service})
    return SecurityHTTPServer((bind, port), handler)


def serve_in_thread(service: Service, bind: str = "127.0.0.1",
                    port: int = 0) -> tuple[ThreadingHTTPServer, threading.Thread]:
    server = make_server(service, bind, port)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    return server, thread


def load_urls(path: str) -> list[str]:
    """Addresses from a JSON file: a list, or {"urls": [...]}."""
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    return [str(u) for u in (data.get("urls", []) if isinstance(data, dict) else data)]


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8443)
    parser.add_argument("--minimum-wait", type=int, default=DEFAULT_MINIMUM_WAIT)
    parser.add_argument("--seed", help="JSON file with lists and breach data")
    parser.add_argument("--test-mode", action="store_true")
    parser.add_argument("--feed", action="append", default=[], metavar="NAME=FILE",
                        help="a JSON file feed; the name is its entries' source")
    parser.add_argument("--rebuild-every", type=float, default=DEFAULT_REBUILD_SECONDS,
                        metavar="SECONDS")
    parser.add_argument("--clean", help="JSON file of clean-set addresses")
    parser.add_argument("--allow", help="JSON file of allowlisted addresses")
    parser.add_argument("--help-dir", type=Path, default=pages.DEFAULT_HELP_DIR,
                        help="folder of the help pages' Markdown (default: docs/help)")
    args = parser.parse_args(argv)
    service = Service(minimum_wait_seconds=args.minimum_wait, test_mode=args.test_mode,
                      help_dir=args.help_dir)
    if args.seed:
        with open(args.seed, encoding="utf-8") as f:
            service.load_seed(json.load(f))
    if args.allow:
        service.allow_urls(load_urls(args.allow))
    if args.feed:
        feeds = []
        for spec in args.feed:
            name, _, path = spec.partition("=")
            if not name or not path:
                parser.error("--feed takes NAME=FILE")
            feeds.append(FileFeed(name, path))
        clean = CleanSet(load_urls(args.clean) if args.clean else [])
        service.builder = ListBuilder(service.lists, feeds, clean)
        service.builder.build()  # lists in place before the first client
        service.builder.start(args.rebuild_every, build_now=False)
    server = make_server(service, args.bind, args.port)
    mode = "TEST MODE (request log on)" if args.test_mode else "production logging"
    print(f"{now()} vbsecurity listening on {args.bind}:{server.server_port}, {mode}",
          file=sys.stderr, flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
