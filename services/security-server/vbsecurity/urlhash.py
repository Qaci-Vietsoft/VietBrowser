"""Safe Browsing URL canonicalization, lookup expressions and hashes.

Follows the v4 "URLs and hashing" rules that Chromium's client applies
(V4ProtocolManagerUtil::UrlToFullHashes): the client hashes, for each visited
URL, up to 5 host suffixes times up to 6 path prefixes, and looks up the first
4 bytes of each SHA-256. A list entry is the hash of one such expression, e.g.
"scam.example/" (the whole site) or "scam.example/login.html" (one page).
"""
from __future__ import annotations

import hashlib
import ipaddress
import posixpath
import re
from urllib.parse import unquote_to_bytes, urlsplit

PREFIX_SIZE = 4


def _unescape_fully(text: str) -> str:
    previous = None
    while previous != text:
        previous = text
        text = unquote_to_bytes(text).decode("latin-1")
    return text


def _escape(text: str) -> str:
    out = []
    for ch in text:
        code = ord(ch)
        if code <= 0x20 or code >= 0x7F or ch in "#%":
            out.append("%%%02X" % code)
        else:
            out.append(ch)
    return "".join(out)


def canonicalize(url: str) -> tuple[str, str, str]:
    """Returns (host, path, query) of the canonical URL; query is "" or "?...".

    Covers the cases Chromium's client meets in practice: scheme, user info,
    port and fragment removed; host lowercased with redundant dots removed;
    path dot-segments resolved and repeated slashes collapsed; percent
    escapes normalised.
    """
    url = re.sub(r"[\t\r\n]", "", url.strip())
    if "://" not in url:
        url = "http://" + url
    url = url.split("#", 1)[0]
    parts = urlsplit(url)
    host = _unescape_fully(parts.hostname or "")
    host = re.sub(r"\.+", ".", host.strip(".")).lower()
    try:
        host = str(ipaddress.ip_address(host))
    except ValueError:
        pass
    path = _unescape_fully(parts.path or "/")
    if not path.startswith("/"):
        path = "/" + path
    trailing = path.endswith("/")
    path = posixpath.normpath(re.sub(r"/+", "/", path))
    if path in (".", "//"):
        path = "/"
    if trailing and not path.endswith("/"):
        path += "/"
    query = "?" + _unescape_fully(parts.query) if "?" in url.split("://", 1)[1] else ""
    return _escape(host), _escape(path), _escape(query)


def _is_ip(host: str) -> bool:
    try:
        ipaddress.ip_address(host)
        return True
    except ValueError:
        return False


def host_suffixes(host: str) -> list[str]:
    if _is_ip(host):
        return [host]
    out = [host]
    labels = host.split(".")
    start = max(1, len(labels) - 5)
    for i in range(start, len(labels) - 1):
        suffix = ".".join(labels[i:])
        if suffix not in out:
            out.append(suffix)
    return out[:5]


def path_prefixes(path: str, query: str) -> list[str]:
    out = []
    if query:
        out.append(path + query)
    out.append(path)
    components = [c for c in path.split("/")[1:-1]] if path != "/" else []
    prefix = "/"
    candidates = [prefix]
    for component in components[:3]:
        prefix += component + "/"
        candidates.append(prefix)
    for candidate in candidates:
        if candidate not in out:
            out.append(candidate)
    return out[:6]


def expressions(url: str) -> list[str]:
    """Every expression the client hashes for `url`."""
    host, path, query = canonicalize(url)
    return [h + p for h in host_suffixes(host) for p in path_prefixes(path, query)]


def full_hash(expression: str) -> bytes:
    return hashlib.sha256(expression.encode("utf-8")).digest()


def site_expression(url: str) -> str:
    """The expression that covers a whole site: "host/"."""
    host, _, _ = canonicalize(url)
    return host + "/"


def page_expression(url: str) -> str:
    """The expression that covers one page: "host/path?query"."""
    host, path, query = canonicalize(url)
    return host + path + query
