"""The Safe Browsing lists the server serves, as v4 list updates and full
hashes (design D2).

Lists are keyed by threat type and entry type and served for every platform:
the feeds VietBrowser merges are not platform-specific. Each list's state is a
digest of its content, so the same content always has the same state, and a
client whose state differs gets a full update. An allowlist removes entries
(false positives) from what is served without touching the feeds.
"""
from __future__ import annotations

import hashlib
import threading
from dataclasses import dataclass, field

from . import proto
from .urlhash import PREFIX_SIZE


@dataclass
class ThreatList:
    threat_type: int
    entry_type: int
    hashes: dict[bytes, set[str]] = field(default_factory=dict)  # full hash -> sources


class ListStore:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._lists: dict[tuple[int, int], ThreatList] = {}
        self._allowlist: set[bytes] = set()

    # --- Changing the lists ---------------------------------------------------

    def add(self, threat_type: int, entry_type: int, full_hashes, source: str) -> None:
        with self._lock:
            key = (threat_type, entry_type)
            lst = self._lists.setdefault(key, ThreatList(threat_type, entry_type))
            for full_hash in full_hashes:
                if len(full_hash) != 32:
                    raise ValueError("full hashes are 32 bytes")
                lst.hashes.setdefault(full_hash, set()).add(source)

    def replace_source(self, threat_type: int, entry_type: int, full_hashes,
                       source: str) -> None:
        """Makes `source`'s entries in a list exactly `full_hashes`."""
        wanted = set(full_hashes)
        with self._lock:
            key = (threat_type, entry_type)
            lst = self._lists.setdefault(key, ThreatList(threat_type, entry_type))
            for full_hash in list(lst.hashes):
                sources = lst.hashes[full_hash]
                if source in sources and full_hash not in wanted:
                    sources.discard(source)
                    if not sources:
                        del lst.hashes[full_hash]
            for full_hash in wanted:
                lst.hashes.setdefault(full_hash, set()).add(source)

    def replace_sources(self, built: dict[str, dict[tuple[int, int], set[bytes]]]) -> None:
        """Makes each named source's entries, in every list, exactly those in
        `built` ({source: {(threat type, entry type): full hashes}}), in one
        step, so that no client is served half a build. Sources not named,
        such as entries added by tests, are left alone."""
        for by_list in built.values():
            for hashes in by_list.values():
                if any(len(h) != 32 for h in hashes):
                    raise ValueError("full hashes are 32 bytes")
        with self._lock:
            for key, lst in self._lists.items():
                for full_hash in list(lst.hashes):
                    sources = lst.hashes[full_hash]
                    for source, by_list in built.items():
                        if source in sources and full_hash not in by_list.get(key, ()):
                            sources.discard(source)
                    if not sources:
                        del lst.hashes[full_hash]
            for source, by_list in built.items():
                for key, hashes in by_list.items():
                    lst = self._lists.setdefault(key, ThreatList(*key))
                    for full_hash in hashes:
                        lst.hashes.setdefault(full_hash, set()).add(source)

    def allow(self, full_hashes) -> None:
        with self._lock:
            self._allowlist.update(full_hashes)

    def is_allowed(self, full_hash: bytes) -> bool:
        with self._lock:
            return full_hash in self._allowlist

    def clear(self) -> None:
        with self._lock:
            self._lists.clear()
            self._allowlist.clear()

    # --- Reading them -----------------------------------------------------------

    def _served(self, key: tuple[int, int]) -> list[bytes]:
        lst = self._lists.get(key)
        if not lst:
            return []
        return [h for h in lst.hashes if h not in self._allowlist]

    def served_hashes(self, threat_type: int, entry_type: int) -> list[bytes]:
        with self._lock:
            return list(self._served((threat_type, entry_type)))

    def sources(self, threat_type: int, entry_type: int, full_hash: bytes) -> set[str]:
        """The sources that list an entry (D2: attribution per source)."""
        with self._lock:
            lst = self._lists.get((threat_type, entry_type))
            return set(lst.hashes.get(full_hash, ())) if lst else set()

    def listings(self, full_hashes) -> list[tuple[int, int, set[str]]]:
        """Each served list that has one of `full_hashes`, with the sources
        that list them (the report page's attribution, D2)."""
        wanted = set(full_hashes)
        found = []
        with self._lock:
            for (threat_type, entry_type), lst in sorted(self._lists.items()):
                sources = set()
                for full_hash in wanted & lst.hashes.keys():
                    if full_hash not in self._allowlist:
                        sources |= lst.hashes[full_hash]
                if sources:
                    found.append((threat_type, entry_type, sources))
        return found

    def sizes(self) -> dict[str, int]:
        names = {v: k for k, v in proto.THREAT_TYPES.items()}
        entry_names = {v: k for k, v in proto.ENTRY_TYPES.items()}
        with self._lock:
            return {f"{names.get(t, t)}/{entry_names.get(e, e)}": len(self._served((t, e)))
                    for (t, e) in self._lists}

    @staticmethod
    def _prefixes(hashes: list[bytes]) -> list[bytes]:
        return sorted({h[:PREFIX_SIZE] for h in hashes})

    def update_response(self, request: proto.UpdateRequest,
                        minimum_wait_seconds: int) -> bytes:
        responses = []
        with self._lock:
            for item in request.lists:
                prefixes = self._prefixes(self._served((item.threat_type,
                                                        item.threat_entry_type)))
                joined = b"".join(prefixes)
                checksum = hashlib.sha256(joined).digest()
                state = checksum[:16]
                if item.state == state:
                    responses.append(proto.ListResponse(
                        item.threat_type, item.platform_type, item.threat_entry_type,
                        proto.PARTIAL_UPDATE, state, checksum))
                else:
                    responses.append(proto.ListResponse(
                        item.threat_type, item.platform_type, item.threat_entry_type,
                        proto.FULL_UPDATE, state, checksum, additions=joined))
        return proto.update_response(responses, minimum_wait_seconds)

    def matches(self, request: proto.FullHashRequest) -> list[proto.Match]:
        platforms = request.platform_types or [proto.PLATFORM_TYPES["ANY_PLATFORM"]]
        out = []
        with self._lock:
            for (threat_type, entry_type) in self._lists:
                if request.threat_types and threat_type not in request.threat_types:
                    continue
                if request.threat_entry_types and entry_type not in request.threat_entry_types:
                    continue
                served = self._served((threat_type, entry_type))
                for prefix in request.prefixes:
                    if not 4 <= len(prefix) <= 32:
                        continue
                    for full_hash in served:
                        if full_hash.startswith(prefix):
                            for platform in platforms:
                                out.append(proto.Match(threat_type, platform,
                                                       entry_type, full_hash))
        return out
