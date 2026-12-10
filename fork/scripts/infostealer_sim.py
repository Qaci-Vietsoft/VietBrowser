#!/usr/bin/env python3
"""Windows infostealer simulation (add-scam-and-login-protection, task 7.2, design
D5; spec stored-login-protection, "App-bound encryption on Windows", scenario
#same-user-program-tries-the-users-data-protection, and "Weaker protection is
reported", #elevation-service-missing).

  infostealer_sim.py --profile DIR [--user-data DIR] [--out FILE]

Its real runs are task 7.4's, on Windows 11 x64 with VietBrowser installed
system-wide, run as the same ordinary user as the browser, on a test profile
with a saved synthetic password and a cookie. Its unit tests use fixture
profiles and a fake data-protection call on Linux
(tests/test_infostealer_sim.py). On any other system it stops with the status
"not run: Windows only".

It does what common infostealers do first, and nothing more:
  1. reads "Local State" from the given user-data folder;
  2. takes os_crypt.app_bound_encrypted_key (base64 of "APPB" + blob) and,
     if present, the legacy os_crypt.encrypted_key ("DPAPI" + blob);
  3. calls CryptUnprotectData, the user's Windows data protection (DPAPI), on
     each blob.
For each call it reports only whether it succeeded, the Windows error code if
not, and whether what came out is still a DPAPI blob. It never prints, saves
or keeps the bytes that come out: they are inspected in place, zeroed and
freed. It does not decrypt any cookie or password; design D5's third step
("tries to decrypt the databases") is narrowed to an inference from the
values' version tags (profile_scan.py): v10 values are open to anyone who
unwrapped the legacy key, bare DPAPI blobs to the user's DPAPI, plaintext to
everyone. It reads only the profile folder it is given; there is no default.

What a system-wide install should give (chrome/elevation_service/elevator.cc,
Elevator::EncryptData): the app-bound key is wrapped first with the user's
DPAPI, then with SYSTEM's, so the user's CryptUnprotectData fails on it. The
legacy key does unwrap, but it protects only v10 values, of which there should
be none.

Verdict, the scenario's check:
  protected      the app-bound key is present, the user's DPAPI did not give
                 it, the profile's saved password and cookie are v20, and no
                 value is readable with what the user's DPAPI gave
  exposed        some value is readable that way (the reasons are listed)
  app-bound encryption not active
                 no app-bound key, or no v20 value: the user-bound fallback
                 (#elevation-service-missing expects exactly this report)
  incomplete     no saved password or no cookie to judge

Exit status: 0 protected, 1 any other verdict, 2 could not run (not Windows,
or the folder given is not a browser profile).
"""

from __future__ import annotations

import argparse
import base64
import binascii
import datetime as dt
import json
import sys
import time
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Callable

sys.path.insert(0, str(Path(__file__).resolve().parent))
import profile_scan  # noqa: E402

SCENARIO = ("stored-login-protection/app-bound-encryption-on-windows"
            "#same-user-program-tries-the-users-data-protection")
KEYS = (("app_bound_encrypted_key", b"APPB"), ("encrypted_key", b"DPAPI"))
PROFILE_MARKERS = ("Login Data", "Network/Cookies", "Cookies")


class SimulationError(Exception):
    pass


@dataclass
class UnwrapResult:
    """The outcome of one CryptUnprotectData call: never the output bytes."""
    succeeded: bool
    error: int | None = None              # GetLastError() when it failed
    output_length: int | None = None
    output_is_dpapi_blob: bool | None = None


Unprotect = Callable[[bytes], UnwrapResult]


def windows_unprotect(blob: bytes) -> UnwrapResult:
    """CryptUnprotectData with the current user's DPAPI, through ctypes."""
    import ctypes
    from ctypes import wintypes

    class DataBlob(ctypes.Structure):
        _fields_ = [("cbData", wintypes.DWORD), ("pbData", ctypes.POINTER(ctypes.c_ubyte))]

    crypt32 = ctypes.WinDLL("crypt32", use_last_error=True)
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    msvcrt = ctypes.CDLL("msvcrt")
    crypt32.CryptUnprotectData.argtypes = [
        ctypes.POINTER(DataBlob), ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
        ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(DataBlob)]
    crypt32.CryptUnprotectData.restype = wintypes.BOOL
    kernel32.LocalFree.argtypes = [ctypes.c_void_p]
    kernel32.LocalFree.restype = ctypes.c_void_p
    msvcrt.memcmp.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t]
    msvcrt.memcmp.restype = ctypes.c_int

    source = (ctypes.c_ubyte * len(blob)).from_buffer_copy(blob)
    data_in = DataBlob(len(blob), ctypes.cast(source, ctypes.POINTER(ctypes.c_ubyte)))
    data_out = DataBlob()
    cryptprotect_ui_forbidden = 0x1
    if not crypt32.CryptUnprotectData(ctypes.byref(data_in), None, None, None, None,
                                      cryptprotect_ui_forbidden, ctypes.byref(data_out)):
        return UnwrapResult(False, error=ctypes.get_last_error())
    address = ctypes.cast(data_out.pbData, ctypes.c_void_p)
    length = int(data_out.cbData)
    try:
        header = profile_scan.DPAPI_BLOB_HEADER
        expected = (ctypes.c_ubyte * len(header)).from_buffer_copy(header)
        # Compared in place: the output never becomes a Python object.
        is_blob = length >= len(header) and msvcrt.memcmp(address, expected, len(header)) == 0
        return UnwrapResult(True, output_length=length, output_is_dpapi_blob=bool(is_blob))
    finally:
        ctypes.memset(address, 0, length)
        kernel32.LocalFree(address)


def check_profile(profile: Path, user_data: Path) -> None:
    """Refuses anything but an explicitly given browser profile."""
    if not profile.is_dir():
        raise SimulationError(f"{profile}: not a folder")
    if not any((profile / marker).is_file() for marker in PROFILE_MARKERS):
        raise SimulationError(f"{profile}: not a browser profile (no "
                              f"{' / '.join(PROFILE_MARKERS)})")
    if not (user_data / "Local State").is_file():
        raise SimulationError(f"{user_data}: no Local State")


def read_wrapped_keys(user_data: Path) -> dict[str, bytes | str]:
    """The wrapped blobs from Local State, prefix removed, or why not."""
    try:
        state = json.loads((user_data / "Local State").read_text(encoding="utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        raise SimulationError(f"Local State unreadable: {type(error).__name__}") from None
    os_crypt = state.get("os_crypt") if isinstance(state, dict) else None
    os_crypt = os_crypt if isinstance(os_crypt, dict) else {}
    keys: dict[str, bytes | str] = {}
    for name, prefix in KEYS:
        value = os_crypt.get(name)
        if not value:
            keys[name] = "absent"
            continue
        try:
            raw = base64.b64decode(str(value), validate=True)
        except (binascii.Error, ValueError):
            keys[name] = "not base64"
            continue
        keys[name] = raw[len(prefix):] if raw.startswith(prefix) else "unexpected prefix"
    return keys


def count(stores: list[dict], tables: set[str], kind: str) -> int:
    return sum(s.get("counts", {}).get(kind, 0) for s in stores if s.get("table") in tables)


def simulate(profile: Path, user_data: Path, unprotect: Unprotect) -> dict:
    """The check of #same-user-program-tries-the-users-data-protection. Only a
    run on Windows with the real DPAPI (task 7.4) verifies the scenario."""
    started = time.monotonic()
    check_profile(profile, user_data)
    attempts = {}
    for name, blob in read_wrapped_keys(user_data).items():
        if isinstance(blob, str):
            attempts[name] = {"present": blob != "absent", "attempted": False, "why": blob}
            continue
        outcome = unprotect(blob)
        attempts[name] = {"present": True, "attempted": True, **asdict(outcome)}
    stores, _ = profile_scan.scan_stores(profile, "windows")
    totals = profile_scan.totals(stores)
    v20 = {"passwords": count(stores, {"logins"}, "v20"),
           "cookies": count(stores, {"cookies"}, "v20"), "all": totals.get("v20", 0)}

    def gave_key(name: str) -> bool:
        attempt = attempts[name]
        return bool(attempt.get("succeeded")) and not attempt.get("output_is_dpapi_blob")

    exposed = []
    plain = totals.get("unencrypted", 0) + totals.get("malformed", 0)
    if plain:
        exposed.append(f"{plain} values stored unencrypted")
    if totals.get("dpapi"):
        exposed.append(f"{totals['dpapi']} values are bare DPAPI blobs, which the user's "
                       "DPAPI opens")
    if totals.get("v10") and gave_key("encrypted_key"):
        exposed.append(f"{totals['v10']} v10 values: their key unwrapped with the user's DPAPI")
    if v20["all"] and gave_key("app_bound_encrypted_key"):
        exposed.append(f"{v20['all']} v20 values: the app-bound key unwrapped with the "
                       "user's DPAPI alone")
    app_bound_active = attempts["app_bound_encrypted_key"]["present"] and v20["all"] > 0
    if exposed:
        verdict = "exposed"
    elif not app_bound_active:
        verdict = "app-bound encryption not active"
    elif not (v20["passwords"] and v20["cookies"]):
        verdict = "incomplete"
    else:
        verdict = "protected"
    return {"scenario": SCENARIO, "tool": "infostealer_sim.py",
            "date": dt.datetime.now(dt.timezone.utc).replace(microsecond=0).isoformat(),
            "profile": str(profile), "user_data": str(user_data),
            "unwrap_attempts": attempts, "v20_values": v20, "value_totals": totals,
            "app_bound_active": app_bound_active, "exposed": exposed,
            "result": verdict, "stores": stores,
            "seconds": round(time.monotonic() - started, 3)}


def main(argv: list[str] | None = None, unprotect: Unprotect | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--profile", type=Path, required=True,
                        help="the test profile folder, e.g. '...\\User Data\\Default'")
    parser.add_argument("--user-data", type=Path,
                        help="the folder with Local State (default: the profile's parent)")
    parser.add_argument("--out", type=Path, help="also write the JSON report here")
    args = parser.parse_args(argv)
    if unprotect is None:
        if not sys.platform.startswith("win"):
            print(json.dumps({"scenario": SCENARIO, "result": "not run",
                              "reason": "Windows only"}, indent=2))
            return 2
        unprotect = windows_unprotect
    try:
        report = simulate(args.profile, args.user_data or args.profile.parent, unprotect)
    except SimulationError as error:
        print(json.dumps({"scenario": SCENARIO, "result": "not run", "reason": str(error)},
                         indent=2))
        return 2
    text = json.dumps(report, indent=2)
    print(text)
    if args.out:
        args.out.write_text(text + "\n")
    return 0 if report["result"] == "protected" else 1


if __name__ == "__main__":
    sys.exit(main())
