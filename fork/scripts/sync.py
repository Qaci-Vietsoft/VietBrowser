#!/usr/bin/env python3
"""Fetch the pinned Chromium release into $VB_CHROMIUM_ROOT (task 1.2, design D2).

Reads fork/chromium.version, writes $VB_CHROMIUM_ROOT/.gclient pointing at
refs/tags/<version>, then runs, in the build container:

  gclient sync --nohooks --no-history -D     (that tag only, without history)
  gclient runhooks                            (toolchains, sysroots, etc.)

and finally checks that src/chrome/VERSION matches the pin and reports the
checkout's disk use.

Usage: sync.py [--target-os linux] [--target-os win] [--skip-hooks] [--check-only]
  --target-os OS   gclient target_os entry; repeatable (default: linux)
  --skip-hooks     do not run gclient runhooks
  --check-only     only compare src/chrome/VERSION with the pin
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_env  # noqa: E402

REPO = build_env.REPO
PIN_FILE = REPO / "fork" / "chromium.version"
SRC_URL = "https://chromium.googlesource.com/chromium/src.git"


def read_pin(path: Path = PIN_FILE) -> dict[str, str]:
    pin: dict[str, str] = {}
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        key, sep, value = line.partition("=")
        if not sep:
            raise ValueError(f"{path}: malformed line {raw!r}")
        pin[key.strip()] = value.strip()
    for key in ("version", "branch", "channel", "date"):
        if not pin.get(key):
            raise ValueError(f"{path}: missing {key}")
    return pin


def gclient_file(version: str, target_os: list[str]) -> str:
    return (
        "# Written by fork/scripts/sync.py from fork/chromium.version. Do not edit.\n"
        "solutions = [\n"
        "  {\n"
        '    "name": "src",\n'
        f'    "url": "{SRC_URL}@refs/tags/{version}",\n'
        '    "managed": False,\n'
        '    "custom_deps": {},\n'
        '    "custom_vars": {},\n'
        "  },\n"
        "]\n"
        f"target_os = {json.dumps(sorted(set(target_os)))}\n"
    )


def checkout_version(root: Path) -> str | None:
    version_file = root / "src" / "chrome" / "VERSION"
    if not version_file.exists():
        return None
    fields = dict(
        line.split("=", 1) for line in version_file.read_text().split() if "=" in line
    )
    return ".".join(fields[k] for k in ("MAJOR", "MINOR", "BUILD", "PATCH"))


def disk_use_gb(root: Path) -> float:
    out = subprocess.run(
        ["du", "-sb", str(root)], capture_output=True, text=True, check=True
    ).stdout
    return int(out.split()[0]) / 1e9


def in_container(*command: str, workdir: str = ".") -> None:
    args = build_env.parse_args(["run", "--workdir", workdir, "--", *command])
    code = build_env.run_command(args)
    if code != 0:
        raise SystemExit(f"sync.py: {' '.join(command)} failed with exit code {code}")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--target-os", action="append", default=None)
    parser.add_argument("--skip-hooks", action="store_true")
    parser.add_argument("--check-only", action="store_true")
    args = parser.parse_args(argv)

    pin = read_pin()
    try:
        root = build_env.chromium_root()
    except build_env.EnvError as error:
        print(f"sync.py: {error}", file=sys.stderr)
        return 2

    if not args.check_only:
        root.mkdir(parents=True, exist_ok=True)
        (root / ".gclient").write_text(
            gclient_file(pin["version"], args.target_os or ["linux"]), encoding="utf-8"
        )
        print(f"Syncing Chromium {pin['version']} ({pin['channel']}, branch {pin['branch']}) "
              f"into {root}", flush=True)
        in_container("gclient", "sync", "--nohooks", "--no-history", "-D")
        if not args.skip_hooks:
            in_container("gclient", "runhooks")

    found = checkout_version(root)
    used = disk_use_gb(root) if root.exists() else 0.0
    free = shutil.disk_usage(root if root.exists() else root.parent).free / 1e9
    print(json.dumps({"pinned": pin["version"], "checkout": found,
                      "checkout_disk_gb": round(used, 1), "free_disk_gb": round(free, 1)}))
    if found != pin["version"]:
        print(f"sync.py: src/chrome/VERSION is {found}, expected {pin['version']}", file=sys.stderr)
        return 1
    if free < build_env.DEFAULT_MIN_FREE_GB:
        print(f"sync.py: only {free:.0f} GB free; at least "
              f"{build_env.DEFAULT_MIN_FREE_GB} GB must stay free", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
