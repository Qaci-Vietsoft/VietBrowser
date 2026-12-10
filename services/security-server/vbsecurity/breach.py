"""Password-breach range answers (design D4, the Pwned Passwords range method).

The client sends the first 5 hexadecimal characters of a password's SHA-1
hash. The answer lists the other 35 characters of every known breached hash
with that prefix, as "SUFFIX:COUNT" lines. With padding, random suffixes with
a count of 0 bring the answer to 800-1,000 lines, so its size reveals nothing
about the prefix.
"""
from __future__ import annotations

import hashlib
import random
import re
import threading

PREFIX_RE = re.compile(r"^[0-9A-Fa-f]{5}$")


def sha1_hex(password: str) -> str:
    return hashlib.sha1(password.encode("utf-8")).hexdigest().upper()


class BreachData:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._by_prefix: dict[str, dict[str, int]] = {}

    def add_hash(self, sha1: str, count: int = 1) -> None:
        sha1 = sha1.upper()
        if not re.fullmatch(r"[0-9A-F]{40}", sha1):
            raise ValueError("SHA-1 hashes are 40 hexadecimal characters")
        with self._lock:
            self._by_prefix.setdefault(sha1[:5], {})[sha1[5:]] = count

    def add_password(self, password: str, count: int = 1) -> None:
        self.add_hash(sha1_hex(password), count)

    def clear(self) -> None:
        with self._lock:
            self._by_prefix.clear()

    def size(self) -> int:
        with self._lock:
            return sum(len(v) for v in self._by_prefix.values())

    def range_answer(self, prefix: str, pad: bool, rng: random.Random | None = None) -> str:
        if not PREFIX_RE.match(prefix):
            raise ValueError("a prefix is 5 hexadecimal characters")
        prefix = prefix.upper()
        with self._lock:
            entries = dict(self._by_prefix.get(prefix, {}))
        lines = {suffix: count for suffix, count in entries.items()}
        if pad:
            rng = rng or random.SystemRandom()
            target = rng.randint(800, 1000)
            while len(lines) < target:
                suffix = "%035X" % rng.getrandbits(140)
                lines.setdefault(suffix, 0)
        return "\r\n".join(f"{s}:{c}" for s, c in sorted(lines.items()))
