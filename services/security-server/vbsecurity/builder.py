"""The list builder job (design D8): merges the threat feeds into the served
Safe Browsing lists, on a schedule.

Each build:
  1. fetches every feed through its adapter. A feed whose fetch fails keeps
     its previous good entries;
  2. drops the entries the allowlist covers (false positives, D2);
  3. checks what is left against the clean set: addresses that must never be
     warned about, such as the real Vietnamese banks. If a feed's update has
     an entry that would make the browser warn about a clean-set address, the
     whole update of that feed is held back and an alert is raised. That
     feed's previous good entries keep being served; other feeds' updates go
     out. Allowlisting the address releases the feed's next update;
  4. publishes every feed's entries into the ListStore in one step, with
     clean-set entries removed once more, in case the clean set grew.

Timing (phishing-protection, "Vietnamese scam sites covered": warned about
within 2 hours of the server receiving a site): a fetched site is served as
soon as its build ends, and a browser then gets it at its next update, at
most 60 minutes later (the server asks for 30). The rebuild interval decides
how soon after a source publishes a site the server receives it; with the
15-minute default, a site is warned about within 75 minutes of being
published, plus build time.

Logging: counts, feed names, error types and clean-set alerts only. A fetch
error's message is not logged, since it may carry a provider URL or key.
"""
from __future__ import annotations

import datetime as dt
import sys
import threading
import time
from dataclasses import asdict, dataclass

from . import proto, urlhash
from .feeds import FeedAdapter, FeedEntry
from .lists import ListStore

DEFAULT_REBUILD_SECONDS = 15 * 60
MAX_ALERTS = 1000

ListKey = tuple[int, int]  # (threat type, entry type)


def utc_now() -> str:
    return dt.datetime.now(dt.timezone.utc).isoformat(timespec="milliseconds")


def _stderr(line: str) -> None:
    sys.stderr.write(f"{utc_now()} {line}\n")


def address_hashes(url: str) -> dict[bytes, str]:
    """Full hashes of every expression the client checks for `url`, so of
    every list entry that would make the browser warn about it, mapped to the
    expression."""
    return {urlhash.full_hash(e): e for e in urlhash.expressions(url)}


def list_name(key: ListKey) -> str:
    threats = {v: k for k, v in proto.THREAT_TYPES.items()}
    entries = {v: k for k, v in proto.ENTRY_TYPES.items()}
    return f"{threats.get(key[0], key[0])}/{entries.get(key[1], key[1])}"


class CleanSet:
    """Addresses that must never be warned about. An entry hits the clean set
    when the browser would warn about one of them because of it: the
    address's own entry, or a broader one such as its whole domain."""

    def __init__(self, urls=()) -> None:
        self._lock = threading.Lock()
        self._hashes: dict[bytes, str] = {}  # full hash -> clean address
        self.add(urls)

    def add(self, urls) -> None:
        with self._lock:
            for url in urls:
                for full_hash in address_hashes(url):
                    self._hashes.setdefault(full_hash, url)

    def address_for(self, full_hash: bytes) -> str | None:
        with self._lock:
            return self._hashes.get(full_hash)

    def __len__(self) -> int:
        with self._lock:
            return len(set(self._hashes.values()))


@dataclass(frozen=True)
class Alert:
    time: str
    kind: str           # "clean-set"
    source: str         # the feed whose update was held back
    list: str           # e.g. "SOCIAL_ENGINEERING/URL"
    listed: str         # the expression the feed listed
    clean_address: str  # the clean-set address it would warn about


@dataclass
class FeedStatus:
    entries: int = 0          # entries served from this feed
    last_fetch: str = ""
    last_success: str = ""    # time of the fetch whose entries are served
    last_error: str = ""      # error type of the last fetch, "" if it worked
    held_back: bool = False   # the last update was held back (clean set)
    bad_entries: int = 0      # entries skipped in the last fetch


def resolve(entry: FeedEntry) -> tuple[ListKey, bytes, str]:
    """An entry's list, full hash and expression; raises KeyError or
    ValueError for an unknown list, scope or an address with no host."""
    key = (proto.THREAT_TYPES[entry.threat_type], proto.ENTRY_TYPES[entry.entry_type])
    if entry.scope == "site":
        expression = urlhash.site_expression(entry.url)
    elif entry.scope == "page":
        expression = urlhash.page_expression(entry.url)
    else:
        raise ValueError("scope is site or page")
    if expression.startswith("/"):
        raise ValueError("no host")
    return key, urlhash.full_hash(expression), expression


class ListBuilder:
    def __init__(self, store: ListStore, feeds: list[FeedAdapter],
                 clean: CleanSet | None = None, log=None, on_alert=()) -> None:
        names = [feed.name for feed in feeds]
        if len(set(names)) != len(names):
            raise ValueError("feed names must differ: they are the entries' sources")
        self.store = store
        self.feeds = list(feeds)
        self.clean = clean if clean is not None else CleanSet()
        self.log = log or _stderr
        self.on_alert = list(on_alert)  # hooks called with each Alert
        self.interval_seconds: float = DEFAULT_REBUILD_SECONDS
        # Per feed: list -> full hash -> expression, of its last good update.
        self._good: dict[str, dict[ListKey, dict[bytes, str]]] = {}
        self._status = {name: FeedStatus() for name in names}
        self._alerts: list[Alert] = []
        self._builds = 0
        self._last_build = ""
        self._build_lock = threading.Lock()
        self._state_lock = threading.Lock()
        self._stop = threading.Event()
        self._thread: threading.Thread | None = None

    # --- Building -------------------------------------------------------------

    def build(self) -> dict:
        """Fetches, checks and publishes once; returns the build's counts."""
        with self._build_lock:
            started = time.monotonic()
            errors = alerts = 0
            for feed in self.feeds:
                fetched = utc_now()
                try:
                    entries = list(feed.fetch())
                except Exception as error:  # any failure: keep the last good entries
                    errors += 1
                    self._set_status(feed.name, last_fetch=fetched,
                                     last_error=type(error).__name__)
                    self.log(f"feed {feed.name}: fetch failed ({type(error).__name__}); "
                             "its previous entries stay")
                    continue
                update, bad = self._resolve_all(entries)
                hits = self._clean_set_hits(feed.name, update)
                if hits:
                    alerts += len(hits)
                    self._set_status(feed.name, last_fetch=fetched, last_error="",
                                     held_back=True, bad_entries=bad)
                    for alert in hits:
                        self._raise(alert)
                    continue
                self._good[feed.name] = update
                self._set_status(feed.name, last_fetch=fetched, last_success=fetched,
                                 last_error="", held_back=False, bad_entries=bad)
            served = self._publish()
            seconds = time.monotonic() - started
            with self._state_lock:
                self._builds += 1
                self._last_build = utc_now()
                number = self._builds
            self.log(f"build {number}: {len(self.feeds)} feeds, {served} entries from feeds, "
                     f"{errors} fetch errors, {alerts} clean-set alerts, {seconds:.3f} s")
            return {"feeds": len(self.feeds), "entries": served, "errors": errors,
                    "alerts": alerts, "seconds": seconds}

    def _resolve_all(self, entries: list[FeedEntry]) -> tuple[dict, int]:
        """The update's entries by list, without allowlisted ones, and the
        number of entries skipped as malformed."""
        update: dict[ListKey, dict[bytes, str]] = {}
        bad = 0
        for entry in entries:
            try:
                key, full_hash, expression = resolve(entry)
            except (KeyError, ValueError):
                bad += 1
                continue
            if not self.store.is_allowed(full_hash):
                update.setdefault(key, {})[full_hash] = expression
        return update, bad

    def _clean_set_hits(self, source: str, update: dict) -> list[Alert]:
        hits = []
        for key, entries in update.items():
            for full_hash, expression in entries.items():
                address = self.clean.address_for(full_hash)
                if address is not None:
                    hits.append(Alert(utc_now(), "clean-set", source, list_name(key),
                                      expression, address))
        return hits

    def _publish(self) -> int:
        built = {}
        for name, by_list in self._good.items():
            built[name] = {key: {h for h in entries if self.clean.address_for(h) is None}
                           for key, entries in by_list.items()}
        # A feed that has never had a good update publishes nothing.
        for name in self._status:
            built.setdefault(name, {})
        self.store.replace_sources(built)
        total = 0
        for name, by_list in built.items():
            count = sum(len(h) for h in by_list.values())
            self._set_status(name, entries=count)
            total += count
        return total

    def _set_status(self, name: str, **values) -> None:
        with self._state_lock:
            for attribute, value in values.items():
                setattr(self._status[name], attribute, value)

    # --- Alerts ---------------------------------------------------------------

    def _raise(self, alert: Alert) -> None:
        with self._state_lock:
            self._alerts.append(alert)
            del self._alerts[:-MAX_ALERTS]
        self.log(f"ALERT clean-set: feed {alert.source} lists {alert.listed} ({alert.list}), "
                 f"which would warn about clean address {alert.clean_address}; "
                 "the feed's update is held back")
        for hook in self.on_alert:
            try:
                hook(alert)
            except Exception as error:  # a broken hook must not stop the build
                self.log(f"alert hook failed ({type(error).__name__})")

    def alerts(self) -> list[Alert]:
        with self._state_lock:
            return list(self._alerts)

    def status(self) -> dict:
        """For the health page: no client data."""
        with self._state_lock:
            return {"builds": self._builds, "last_build": self._last_build,
                    "interval_seconds": self.interval_seconds,
                    "clean_set": len(self.clean), "alerts": len(self._alerts),
                    "last_alert": self._alerts[-1].time if self._alerts else "",
                    "feeds": {name: asdict(s) for name, s in self._status.items()}}

    # --- Schedule -------------------------------------------------------------

    def start(self, interval_seconds: float = DEFAULT_REBUILD_SECONDS,
              build_now: bool = True) -> None:
        """Rebuilds every `interval_seconds` in a background thread."""
        if self._thread is not None:
            raise RuntimeError("already started")
        self.interval_seconds = interval_seconds
        self._stop.clear()
        self._thread = threading.Thread(target=self._run, args=(build_now,),
                                        name="vbsecurity-builder", daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._stop.set()
        if self._thread is not None:
            self._thread.join(timeout=10)
            self._thread = None

    def _run(self, build_now: bool) -> None:
        if not build_now and self._stop.wait(self.interval_seconds):
            return
        while True:
            try:
                self.build()
            except Exception as error:  # keep the schedule going
                self.log(f"build failed ({type(error).__name__})")
            if self._stop.wait(self.interval_seconds):
                return
