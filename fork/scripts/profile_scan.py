#!/usr/bin/env python3
"""Profile scan: are saved passwords, cookies and other stored secrets encrypted,
and with which key? (add-scam-and-login-protection, task 7.2, design D5; spec
stored-login-protection, "No unencrypted saved passwords on release platforms",
scenario #profile-files-inspected, and the app-bound check of "App-bound
encryption on Windows" and "Weaker protection is reported").

  profile_scan.py --profile DIR [--user-data DIR] [--platform windows|mac|linux]
                  [--expect app-bound|user-bound|keychain|secret-service]
                  [--search-text TEXT | --search-text-file FILE] [--out FILE]

DIR is a browser profile folder (e.g. ".../User Data/Default"); --user-data is
the folder with "Local State" (default: the profile's parent). The real runs
are task 7.4 (Windows) and 7.5 (macOS), on a test profile with a saved
synthetic password; close the browser first. Its unit tests use fixture
profiles on Linux (tests/test_profile_scan.py).

What it reads, opening each SQLite file read-only:
  Login Data, Login Data For Account   logins.password_value, password_notes.value
  Network/Cookies, Cookies,            cookies.encrypted_value, and cookies.value
    Extension Cookies                  (the plaintext column, which must be empty)
  Web Data, Account Web Data           encrypted card numbers, IBANs, card security
                                       codes, payment instruments, sign-in tokens
  Local State                          whether os_crypt.app_bound_encrypted_key
                                       ("APPB" + blob) and os_crypt.encrypted_key
                                       ("DPAPI" + blob) are present
Each non-empty value is classified by Chromium's version tag (os_crypt async
key providers in components/os_crypt/async/browser/ and
chrome/browser/os_crypt/app_bound_encryption_provider_win.h):
  v20  Windows app-bound key (elevation service), AES-256-GCM
  v10  Windows: the user's DPAPI key, AES-256-GCM (user-bound only);
       macOS: the Keychain key, AES-128-CBC;
       Linux: a key built into the browser ("peanuts", posix_key_provider.cc)
  v11  Linux secret service key, AES-128-CBC
  v12  Linux secret portal key, AES-256-GCM
  dpapi    a bare DPAPI blob (Windows before v10; user-bound only)
  malformed  a version tag on a value of the wrong length: may be plaintext
  unencrypted  anything else
The expected protection (--expect) is by default v20 on Windows (app-bound),
v10 on macOS (Keychain), v11 or v12 on Linux; "user-bound" (v10) is for a
Windows per-user install, which has no elevation service. Any unencrypted or
malformed value fails, and so does Linux v10.

With --search-text, every file in the profile folder (and Local State) is
searched for the synthetic password, as UTF-8 and UTF-16LE: the scenario's own
check.

It never prints or writes a stored value, a key, or the search text: only
version tags, counts, and file, table and column names. It does not copy the
databases.

Exit status: 0 when every check passes, 1 when one fails or a check could not
be done ("incomplete"), 2 when the scan could not run.
"""

from __future__ import annotations

import argparse
import base64
import binascii
import datetime as dt
import json
import re
import sqlite3
import sys
import time
from pathlib import Path

SCENARIO = ("stored-login-protection/no-unencrypted-saved-passwords-on-release-platforms"
            "#profile-files-inspected")
PLATFORMS = ("windows", "mac", "linux")

LOGIN_FILES = ("Login Data", "Login Data For Account")
COOKIE_FILES = ("Network/Cookies", "Cookies", "Extension Cookies")
WEB_DATA_FILES = ("Web Data", "Account Web Data")
# (files, table, column, what it holds, plaintext column)
STORES = [
    (LOGIN_FILES, "logins", "password_value", "password", False),
    (LOGIN_FILES, "password_notes", "value", "password note", False),
    (COOKIE_FILES, "cookies", "encrypted_value", "cookie", False),
    (COOKIE_FILES, "cookies", "value", "cookie", True),
    (WEB_DATA_FILES, "credit_cards", "card_number_encrypted", "card number", False),
    (WEB_DATA_FILES, "local_ibans", "value_encrypted", "IBAN", False),
    (WEB_DATA_FILES, "local_stored_cvc", "value_encrypted", "card security code", False),
    (WEB_DATA_FILES, "server_stored_cvc", "value_encrypted", "card security code", False),
    (WEB_DATA_FILES, "generic_payment_instruments", "serialized_value_encrypted",
     "payment instrument", False),
    (WEB_DATA_FILES, "token_service", "encrypted_token", "sign-in token", False),
]

# What each tag means on each platform, and its ciphertext layout.
GCM, CBC = "aes-256-gcm", "aes-128-cbc"
TAGS = {
    "windows": {"v10": ("user-bound (DPAPI key)", GCM), "v20": ("app-bound", GCM)},
    "mac": {"v10": ("Keychain key", CBC)},
    "linux": {"v10": ("key built into the browser", CBC), "v11": ("secret service key", CBC),
              "v12": ("secret portal key", GCM)},
}
# --expect: the protection a run expects. The default is each platform's
# release expectation; "user-bound" is for Windows per-user installs, which
# fall back to the user's DPAPI (design D5, spec "Weaker protection is reported").
EXPECTATIONS = {
    "app-bound": ("windows", {"v20"}, "app-bound encryption (v20) for every value"),
    "user-bound": ("windows", {"v10"}, "the user's DPAPI key (v10) for every value"),
    "keychain": ("mac", {"v10"}, "the Keychain key (v10) for every value"),
    "secret-service": ("linux", {"v11", "v12"},
                       "the secret service or portal key (v11/v12) for every value"),
}
DEFAULT_EXPECTATION = {"windows": "app-bound", "mac": "keychain", "linux": "secret-service"}
BUILT_IN_KEY_TAGS = {"linux": {"v10"}}
# A DPAPI blob starts with dwVersion 1 and the provider GUID
# df9d8cd0-1501-11d1-8c7a-00c04fc297eb.
DPAPI_BLOB_HEADER = bytes.fromhex("01000000d08c9ddf0115d1118c7a00c04fc297eb")
TAG_RE = re.compile(rb"^v\d\d")
SEARCH_CHUNK = 1 << 20
OPEN_TIMEOUT = 2.0      # seconds to wait for a lock held by a running browser


class ScanError(Exception):
    pass


def host_platform() -> str:
    if sys.platform.startswith("win"):
        return "windows"
    return "mac" if sys.platform == "darwin" else "linux"


def now() -> str:
    return dt.datetime.now(dt.timezone.utc).replace(microsecond=0).isoformat()


# --- classifying values ------------------------------------------------------

def classify(value, platform: str, plaintext_column: bool = False) -> str:
    """The version tag of one stored value, or "empty", "dpapi", "malformed",
    "unencrypted". Never returns any part of the value itself."""
    if value is None:
        return "empty"
    if isinstance(value, str):
        data = value.encode("utf-8", "surrogatepass")
    elif isinstance(value, (bytes, bytearray, memoryview)):
        data = bytes(value)
    else:
        data = str(value).encode()
    if not data:
        return "empty"
    if plaintext_column:
        return "unencrypted"
    if data.startswith(DPAPI_BLOB_HEADER):
        return "dpapi"
    if not TAG_RE.match(data):
        return "unencrypted"
    tag = data[:3].decode("ascii")
    layout = TAGS.get(platform, {}).get(tag, (None, None))[1]
    body = len(data) - 3
    gcm_shaped = body >= 12 + 16
    cbc_shaped = body >= 16 and body % 16 == 0
    if layout == GCM and not gcm_shaped or layout == CBC and not cbc_shaped:
        return "malformed"
    if layout is None and not (gcm_shaped or cbc_shaped):
        return "malformed"
    return tag


def open_read_only(path: Path) -> tuple[sqlite3.Connection, str | None]:
    """Opens without writing anything; falls back to immutable mode (which
    skips a write-ahead log) when a plain read-only open fails."""
    uri = path.resolve().as_uri()

    def probe(query: str) -> sqlite3.Connection:
        connection = sqlite3.connect(f"{uri}?{query}", uri=True, timeout=OPEN_TIMEOUT)
        try:
            connection.execute("SELECT count(*) FROM sqlite_master").fetchone()
        except sqlite3.DatabaseError:
            connection.close()
            raise
        return connection

    try:
        return probe("mode=ro"), None
    except sqlite3.OperationalError as error:
        if "locked" in str(error):
            raise ScanError(f"locked ({error}): close the browser first") from None
        return (probe("mode=ro&immutable=1"),
                f"opened immutable after: {error}; write-ahead log not read")


def scan_column(connection: sqlite3.Connection, table: str, column: str, platform: str,
                plaintext_column: bool) -> dict | None:
    """Counts per class for one column, or None when the table or column does
    not exist in this file."""
    columns = {row[1] for row in connection.execute(f'PRAGMA table_info("{table}")')}
    if column not in columns:
        return None
    counts: dict[str, int] = {}
    rows = 0
    for (value,) in connection.execute(f'SELECT "{column}" FROM "{table}"'):
        rows += 1
        kind = classify(value, platform, plaintext_column)
        counts[kind] = counts.get(kind, 0) + 1
    return {"rows": rows, "counts": dict(sorted(counts.items()))}


def scan_stores(profile: Path, platform: str) -> tuple[list[dict], list[str]]:
    """One entry per (file, table, column) found, and the store files absent."""
    by_file: dict[str, list[tuple]] = {}
    for files, table, column, holds, plaintext in STORES:
        for name in files:
            by_file.setdefault(name, []).append((table, column, holds, plaintext))
    results, missing = [], []
    for name, columns in by_file.items():
        path = profile / name
        if not path.is_file():
            missing.append(name)
            continue
        try:
            connection, note = open_read_only(path)
        except (ScanError, sqlite3.DatabaseError) as error:
            results.append({"file": name, "error": str(error)})
            continue
        try:
            for table, column, holds, plaintext in columns:
                try:
                    found = scan_column(connection, table, column, platform, plaintext)
                except sqlite3.DatabaseError as error:
                    results.append({"file": name, "table": table, "column": column,
                                    "holds": holds, "error": str(error)})
                    continue
                if found is not None:
                    entry = {"file": name, "table": table, "column": column, "holds": holds,
                             "plaintext_column": plaintext, **found}
                    if note:
                        entry["note"] = note
                    results.append(entry)
        finally:
            connection.close()
    return results, missing


# --- Local State ----------------------------------------------------------------

def local_state_keys(user_data: Path) -> dict:
    """Whether the os_crypt keys are present and well-formed. Never the keys."""
    path = user_data / "Local State"
    if not path.is_file():
        return {"found": False}
    try:
        state = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        return {"found": True, "error": f"unreadable: {type(error).__name__}"}
    os_crypt = state.get("os_crypt") if isinstance(state, dict) else None
    os_crypt = os_crypt if isinstance(os_crypt, dict) else {}
    result = {"found": True}
    for name, prefix in (("app_bound_encrypted_key", b"APPB"), ("encrypted_key", b"DPAPI")):
        result[name] = describe_key(os_crypt.get(name), prefix)
    return result


def describe_key(value, prefix: bytes) -> dict:
    if not value:
        return {"present": False}
    try:
        raw = base64.b64decode(str(value), validate=True)
    except (binascii.Error, ValueError):
        return {"present": True, "format": "not base64"}
    well_formed = raw.startswith(prefix) and len(raw) > len(prefix)
    return {"present": True, "format": prefix.decode() if well_formed else "unexpected prefix"}


# --- searching for the synthetic password ---------------------------------------------

def search_files(paths: list[Path], root: Path, text: str) -> dict:
    """Which files contain text (UTF-8 or UTF-16LE). Reports names only."""
    needles = sorted({text.encode("utf-8"), text.encode("utf-16-le")}, key=len)
    overlap = max(len(n) for n in needles) - 1
    found, unreadable, files, total = [], [], 0, 0
    for path in paths:
        try:
            name = str(path.relative_to(root))
        except ValueError:
            name = path.name
        try:
            hit = False
            with path.open("rb") as handle:
                tail = b""
                while not hit:
                    chunk = handle.read(SEARCH_CHUNK)
                    if not chunk:
                        break
                    total += len(chunk)
                    window = tail + chunk
                    hit = any(needle in window for needle in needles)
                    tail = window[-overlap:] if overlap else b""
            files += 1
            if hit:
                found.append(name)
        except OSError as error:
            unreadable.append(f"{name}: {type(error).__name__}")
    return {"status": "run", "files_searched": files, "bytes_searched": total,
            "encodings": ["utf-8", "utf-16-le"], "found_in": sorted(found),
            "unreadable": sorted(unreadable)}


def profile_files(profile: Path, user_data: Path) -> list[Path]:
    paths = sorted(p for p in profile.rglob("*") if p.is_file() and not p.is_symlink())
    local_state = user_data / "Local State"
    if local_state.is_file() and local_state not in paths:
        paths.append(local_state)
    return paths


# --- verdict ------------------------------------------------------------------------

def totals(stores: list[dict]) -> dict[str, int]:
    result: dict[str, int] = {}
    for store in stores:
        for kind, count in store.get("counts", {}).items():
            if kind != "empty":
                result[kind] = result.get(kind, 0) + count
    return dict(sorted(result.items()))


def protection_level(platform: str, found: dict[str, int]) -> str:
    tags = {k for k in found if k not in ("unencrypted", "malformed")}
    if not tags and not found:
        return "no stored values"
    if found.get("unencrypted") or found.get("malformed"):
        return "unencrypted values present"
    names = sorted({TAGS.get(platform, {}).get(t, (f"unknown version {t}",))[0]
                    if t != "dpapi" else "user-bound (DPAPI blob)" for t in tags})
    return names[0] if len(names) == 1 else "mixed: " + ", ".join(names)


def check(name: str, result: str, detail) -> dict:
    return {"name": name, "result": result, "detail": detail}


def verdict(platform: str, stores: list[dict], keys: dict, search: dict,
            expectation: str) -> list[dict]:
    _, expected_tags, expected_text = EXPECTATIONS[expectation]
    found = totals(stores)
    checks = []
    errors = [f"{s['file']}{'/' + s['table'] if 'table' in s else ''}: {s['error']}"
              for s in stores if "error" in s]
    if errors:
        checks.append(check("every store file could be read", "not run", errors))
    bad = {k: found[k] for k in ("unencrypted", "malformed") if found.get(k)}
    where = sorted(f"{s['file']}: {s['table']}.{s['column']}" for s in stores
                   if any(s.get("counts", {}).get(k) for k in ("unencrypted", "malformed")))
    checks.append(check("no unencrypted stored secrets", "fail" if bad else "pass",
                        {"counts": bad, "where": where} if bad else "none found"))
    built_in = {t: found[t] for t in BUILT_IN_KEY_TAGS.get(platform, ()) if found.get(t)}
    checks.append(check("no key built into the browser", "fail" if built_in else "pass",
                        {"counts": built_in, "meaning": "v10 on Linux uses the fixed key "
                         "'peanuts' (posix_key_provider.cc)"} if built_in else "none found"))
    encrypted = {k: v for k, v in found.items() if k not in ("unencrypted", "malformed")}
    other = {k: v for k, v in encrypted.items() if k not in expected_tags}
    expected_ok = bool(encrypted) and not other and not bad
    detail = {"expected": expected_text, "found": encrypted}
    if expectation == "app-bound":
        app_bound = keys.get("app_bound_encrypted_key", {})
        detail["local_state_app_bound_key"] = app_bound.get("format", "absent")
        expected_ok = expected_ok and app_bound.get("format") == "APPB"
    if not encrypted and not bad:
        checks.append(check("expected protection", "not run", "no stored values found"))
    else:
        checks.append(check("expected protection", "pass" if expected_ok else "fail", detail))
    passwords = sum(s["rows"] - s["counts"].get("empty", 0) for s in stores
                    if s.get("table") == "logins" and "counts" in s)
    checks.append(check("the profile has a saved password", "pass" if passwords else "not run",
                        f"{passwords} saved passwords" if passwords else
                        "no saved password: save a synthetic one first (spec GIVEN)"))
    if search.get("status") != "run":
        checks.append(check("password text not found in any file", "not run",
                            "no --search-text given"))
    elif search["found_in"]:
        checks.append(check("password text not found in any file", "fail",
                            {"found_in": search["found_in"]}))
    elif search["unreadable"]:
        checks.append(check("password text not found in any file", "not run",
                            {"unreadable": search["unreadable"]}))
    else:
        checks.append(check("password text not found in any file", "pass",
                            f"{search['files_searched']} files searched"))
    return checks


def overall(checks: list[dict]) -> str:
    results = {c["result"] for c in checks}
    return "fail" if "fail" in results else "incomplete" if "not run" in results else "pass"


def scan(profile: Path, user_data: Path | None = None, platform: str | None = None,
         search_text: str | None = None, expectation: str | None = None) -> dict:
    started = time.monotonic()
    platform = platform or host_platform()
    if platform not in PLATFORMS:
        raise ScanError(f"unknown platform {platform!r}")
    expectation = expectation or DEFAULT_EXPECTATION[platform]
    if EXPECTATIONS.get(expectation, ("",))[0] != platform:
        raise ScanError(f"--expect {expectation} does not apply to {platform}")
    if not profile.is_dir():
        raise ScanError(f"{profile}: not a folder")
    user_data = user_data or profile.parent
    stores, missing = scan_stores(profile, platform)
    keys = local_state_keys(user_data)
    search = (search_files(profile_files(profile, user_data), user_data, search_text)
              if search_text else {"status": "not run"})
    checks = verdict(platform, stores, keys, search, expectation)
    return {"scenario": SCENARIO, "tool": "profile_scan.py", "date": now(),
            "platform": platform, "profile": str(profile), "user_data": str(user_data),
            "expectation": expectation, "expected": EXPECTATIONS[expectation][2],
            "protection": protection_level(platform, totals(stores)),
            "totals": totals(stores), "stores": stores, "missing_files": missing,
            "local_state": keys, "search": search, "checks": checks,
            "result": overall(checks), "seconds": round(time.monotonic() - started, 3)}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--profile", type=Path, required=True,
                        help="the profile folder, e.g. '.../User Data/Default'")
    parser.add_argument("--user-data", type=Path,
                        help="the folder with Local State (default: the profile's parent)")
    parser.add_argument("--platform", choices=PLATFORMS,
                        help="the platform the profile comes from (default: this one)")
    parser.add_argument("--expect", choices=sorted(EXPECTATIONS),
                        help="expected protection (default: app-bound on Windows, keychain "
                             "on macOS, secret-service on Linux; user-bound for a Windows "
                             "per-user install)")
    text = parser.add_mutually_exclusive_group()
    text.add_argument("--search-text", help="the synthetic password to search for")
    text.add_argument("--search-text-file", type=Path,
                      help="a file holding the synthetic password (first line)")
    parser.add_argument("--out", type=Path, help="also write the JSON report here")
    args = parser.parse_args(argv)
    search_text = args.search_text
    if args.search_text_file:
        search_text = args.search_text_file.read_text(encoding="utf-8").splitlines()[0]
    if search_text is not None and len(search_text) < 6:
        parser.error("the search text must be at least 6 characters")
    try:
        report = scan(args.profile, args.user_data, args.platform, search_text, args.expect)
    except ScanError as error:
        print(f"profile_scan: {error}", file=sys.stderr)
        return 2
    text_out = json.dumps(report, indent=2)
    print(text_out)
    if args.out:
        args.out.write_text(text_out + "\n")
    return 0 if report["result"] == "pass" else 1


if __name__ == "__main__":
    sys.exit(main())
