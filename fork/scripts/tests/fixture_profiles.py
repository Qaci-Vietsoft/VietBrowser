"""Fixture browser profiles for tests/test_profile_scan.py and
tests/test_infostealer_sim.py (add-scam-and-login-protection, task 7.2).

Builds a user-data folder with a "Local State" and a profile folder holding
small SQLite databases with the tables and columns Chromium uses
(components/password_manager/.../login_database.cc,
net/extras/sqlite/sqlite_persistent_cookie_store.cc,
components/autofill/.../payments_autofill_table.cc,
components/signin/public/webdata/token_service_table.cc), reduced to the
columns that matter. Values are synthetic: a version tag and random bytes of
the right layout, or a known plaintext for the failing cases. Nothing here is
a real key, password or cookie.
"""

from __future__ import annotations

import base64
import contextlib
import json
import os
import sqlite3
from pathlib import Path

PLAINTEXT_PASSWORD = "Synthetic-Pa55word-7.2"
DPAPI_HEADER = bytes.fromhex("01000000d08c9ddf0115d1118c7a00c04fc297eb")


@contextlib.contextmanager
def database(path: Path):
    """A new SQLite file, written without fsync (fixtures only), then closed."""
    db = sqlite3.connect(path)
    try:
        db.execute("PRAGMA synchronous=OFF")
        db.execute("PRAGMA journal_mode=MEMORY")
        yield db
        db.commit()
    finally:
        db.close()


def gcm(tag: str, size: int = 20) -> bytes:
    """tag + 12-byte nonce + ciphertext + 16-byte GCM tag (Windows v10/v20)."""
    return tag.encode() + os.urandom(12 + size + 16)


def cbc(tag: str, blocks: int = 2) -> bytes:
    """tag + whole AES blocks (macOS v10, Linux v10/v11)."""
    return tag.encode() + os.urandom(16 * blocks)


def dpapi_blob(size: int = 60) -> bytes:
    return DPAPI_HEADER + os.urandom(size)


class FixtureProfile:
    def __init__(self, root: Path) -> None:
        self.user_data = root / "User Data"
        self.profile = self.user_data / "Default"
        self.profile.mkdir(parents=True)
        self.app_bound_key_b64: str | None = None
        self.legacy_key_b64: str | None = None
        self.app_bound_blob: bytes | None = None
        self.legacy_blob: bytes | None = None

    def local_state(self, app_bound: bool = True, legacy: bool = True,
                    extra: dict | None = None) -> "FixtureProfile":
        os_crypt = dict(extra or {})
        if app_bound:
            self.app_bound_blob = os.urandom(300)
            self.app_bound_key_b64 = base64.b64encode(b"APPB" + self.app_bound_blob).decode()
            os_crypt["app_bound_encrypted_key"] = self.app_bound_key_b64
        if legacy:
            self.legacy_blob = dpapi_blob(200)
            self.legacy_key_b64 = base64.b64encode(b"DPAPI" + self.legacy_blob).decode()
            os_crypt["encrypted_key"] = self.legacy_key_b64
        (self.user_data / "Local State").write_text(json.dumps(
            {"os_crypt": os_crypt, "browser": {"enabled_labs_experiments": []}}))
        return self

    def logins(self, *passwords, notes=(), name: str = "Login Data") -> "FixtureProfile":
        with database(self.profile / name) as db:
            db.execute("CREATE TABLE logins (origin_url VARCHAR NOT NULL, username_value "
                       "VARCHAR, password_value BLOB, signon_realm VARCHAR NOT NULL)")
            db.execute("CREATE TABLE password_notes (id INTEGER PRIMARY KEY, parent_id "
                       "INTEGER NOT NULL, key VARCHAR NOT NULL, value BLOB)")
            db.executemany("INSERT INTO logins VALUES (?, 'tester', ?, ?)",
                           [(f"https://site{i}.test/", p, f"https://site{i}.test/")
                            for i, p in enumerate(passwords)])
            db.executemany("INSERT INTO password_notes (parent_id, key, value) VALUES (1, '', ?)",
                           [(n,) for n in notes])
        return self

    def cookies(self, *encrypted, plain_values=(), name: str = "Network/Cookies") \
            -> "FixtureProfile":
        path = self.profile / name
        path.parent.mkdir(parents=True, exist_ok=True)
        with database(path) as db:
            db.execute("CREATE TABLE cookies (host_key TEXT NOT NULL, name TEXT NOT NULL, "
                       "value TEXT NOT NULL, encrypted_value BLOB NOT NULL)")
            db.executemany("INSERT INTO cookies VALUES ('site.test', ?, '', ?)",
                           [(f"c{i}", e) for i, e in enumerate(encrypted)])
            db.executemany("INSERT INTO cookies VALUES ('site.test', ?, ?, x'')",
                           [(f"p{i}", v) for i, v in enumerate(plain_values)])
        return self

    def web_data(self, cards=(), tokens=()) -> "FixtureProfile":
        with database(self.profile / "Web Data") as db:
            db.execute("CREATE TABLE credit_cards (guid VARCHAR PRIMARY KEY, "
                       "card_number_encrypted BLOB)")
            db.execute("CREATE TABLE token_service (service VARCHAR PRIMARY KEY, "
                       "encrypted_token BLOB)")
            db.executemany("INSERT INTO credit_cards VALUES (?, ?)",
                           [(f"g{i}", c) for i, c in enumerate(cards)])
            db.executemany("INSERT INTO token_service VALUES (?, ?)",
                           [(f"s{i}", t) for i, t in enumerate(tokens)])
        return self

    def file(self, relative: str, data: bytes) -> "FixtureProfile":
        path = self.profile / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return self
