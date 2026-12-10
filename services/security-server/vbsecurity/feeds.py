"""Threat feeds the list builder merges (design D2, D8).

A feed adapter fetches one source's current entries: an address, the list it
belongs on, and whether it covers the whole site or one page. The builder
stamps every entry with the adapter's name as its source, so one feed cannot
put entries under another's name, and the lists keep a source per entry.

Only test feeds exist so far: one held in memory and one read from a JSON
file. The adapters for the chosen global feed and Vietnamese sources are task
5.2; they implement the same `FeedAdapter` interface.
"""
from __future__ import annotations

import json
import threading
from dataclasses import dataclass
from pathlib import Path
from typing import Protocol


@dataclass(frozen=True)
class FeedEntry:
    url: str
    threat_type: str = "SOCIAL_ENGINEERING"  # a name in proto.THREAT_TYPES
    entry_type: str = "URL"                  # a name in proto.ENTRY_TYPES
    scope: str = "site"                      # "site" (the whole host) or "page"
    source: str = ""                         # set by the builder: the feed's name


class FeedAdapter(Protocol):
    """One threat source. `fetch` returns all of its current entries, or
    raises; the builder then keeps serving the feed's previous good entries."""

    name: str

    def fetch(self) -> list[FeedEntry]:
        ...


def entry_from_json(item) -> FeedEntry:
    """A feed entry from JSON: a URL string, or an object with "url" and
    optionally "threat_type", "entry_type" and "scope"."""
    if isinstance(item, str):
        return FeedEntry(item)
    return FeedEntry(str(item["url"]), str(item.get("threat_type", "SOCIAL_ENGINEERING")),
                     str(item.get("entry_type", "URL")), str(item.get("scope", "site")))


def entries_from_json(data) -> list[FeedEntry]:
    """Entries from {"entries": [...]} or a bare list."""
    items = data.get("entries", []) if isinstance(data, dict) else data
    return [entry_from_json(item) for item in items]


class MemoryFeed:
    """A test feed held in memory: tests add and remove entries, and can make
    its fetches fail."""

    def __init__(self, name: str, entries=()) -> None:
        self.name = name
        self._lock = threading.Lock()
        self._entries: list[FeedEntry] = list(entries)
        self.fail: Exception | None = None  # raised by fetch while set

    def add(self, url: str, threat_type: str = "SOCIAL_ENGINEERING", scope: str = "site",
            entry_type: str = "URL") -> None:
        with self._lock:
            self._entries.append(FeedEntry(url, threat_type, entry_type, scope))

    def remove(self, url: str) -> None:
        with self._lock:
            self._entries = [e for e in self._entries if e.url != url]

    def fetch(self) -> list[FeedEntry]:
        if self.fail is not None:
            raise self.fail
        with self._lock:
            return list(self._entries)


class FileFeed:
    """A test feed read from a JSON file at every fetch (see
    `entries_from_json` for the format). Also suits VietBrowser's own lists."""

    def __init__(self, name: str, path) -> None:
        self.name = name
        self.path = Path(path)

    def fetch(self) -> list[FeedEntry]:
        with open(self.path, encoding="utf-8") as f:
            return entries_from_json(json.load(f))
