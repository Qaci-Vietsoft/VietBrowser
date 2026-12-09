#!/usr/bin/env python3
"""Release record and Chromium version currency (task 5.1, design D3 and D10).

  currency.py record [--target linux-dev]
      write out/<target>/release-record.json: the VietBrowser version, the
      Chromium version, branch and channel the build follows, and the commits
      it was built from (engine-security-currency/built-from-a-tracked-
      chromium-branch#release-record)
  currency.py check [--target linux-dev] [--releases FILE] [--today YYYY-MM-DD]
      compare the release record with Chrome's published releases of the
      tracked channel (release-blocked-when-security-fixes-are-missing,
      supported-branch-only). --releases reads a saved dashboard answer
      instead of fetching it (used by tests).

Release data comes from the Chromium release dashboard (DASHBOARD below). The
build machine contacts it; the browser never does. Extended Stable has no Linux
channel, so the Windows releases are used for every platform (they list the
same versions as macOS).

Every published release of the tracked branch is treated as a security
release: Chrome's stable updates almost always carry security fixes, and the
dashboard does not say which ones do. This can only make the check stricter.

Exit status: 0 when the check passes, 1 when it fails, 2 on errors.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import subprocess
import sys
import urllib.request
from dataclasses import dataclass, field
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
VERSION_FILE = REPO / "fork" / "chromium.version"
VIETBROWSER_VERSION_FILE = REPO / "fork" / "src" / "vietbrowser" / "VERSION"
DASHBOARD = "https://chromiumdash.appspot.com/fetch_releases"
DASHBOARD_PLATFORM = "Windows"
SECURITY_DAYS = 7  # engine-security-currency: release blocked after 7 days
RECORD_NAME = "release-record.json"


class CurrencyError(Exception):
    pass


@dataclass(frozen=True)
class Release:
    version: str
    milestone: int
    published: dt.date

    @property
    def key(self) -> tuple[int, ...]:
        return version_key(self.version)

    @property
    def branch(self) -> str:
        return self.version.split(".")[2]


@dataclass
class Result:
    check: str
    passed: bool
    summary: str
    findings: list[dict] = field(default_factory=list)


def version_key(version: str) -> tuple[int, ...]:
    parts = version.split(".")
    if len(parts) != 4 or not all(p.isdigit() for p in parts):
        raise CurrencyError(f"not a Chromium version: {version!r}")
    return tuple(int(p) for p in parts)


def read_key_values(path: Path) -> dict[str, str]:
    values = {}
    for line in path.read_text().splitlines():
        line = line.strip()
        if line and not line.startswith("#") and "=" in line:
            key, value = line.split("=", 1)
            values[key.strip()] = value.strip()
    return values


def chromium_root() -> Path:
    return Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser()


def checkout_version(src: Path) -> str:
    """The Chromium version of the checkout, from chrome/VERSION."""
    values = read_key_values(src / "chrome" / "VERSION")
    return ".".join(values[k] for k in ("MAJOR", "MINOR", "BUILD", "PATCH"))


def git_head(path: Path) -> str:
    head = subprocess.run(["git", "-C", str(path), "rev-parse", "HEAD"],
                          capture_output=True, text=True).stdout.strip()
    dirty = subprocess.run(["git", "-C", str(path), "status", "--porcelain"],
                           capture_output=True, text=True).stdout.strip()
    return head + ("-dirty" if dirty else "") if head else "unknown"


def make_record(target: str, src: Path, now: dt.datetime | None = None) -> dict:
    tracked = read_key_values(VERSION_FILE)
    version = checkout_version(src)
    if version != tracked["version"]:
        raise CurrencyError(f"the checkout is Chromium {version}, but fork/chromium.version "
                            f"says {tracked['version']}: sync before recording a release")
    args_gn = src / "out" / target / "args.gn"
    return {
        "product": "VietBrowser",
        "vietbrowser_version": VIETBROWSER_VERSION_FILE.read_text().strip(),
        "chromium_version": version,
        "chromium_branch": tracked["branch"],
        "chromium_channel": tracked["channel"],
        "chromium_commit": tracked.get("commit", ""),
        "vietbrowser_commit": git_head(REPO),
        "target": target,
        "build_arguments": args_gn.read_text() if args_gn.exists() else None,
        "created": (now or dt.datetime.now(dt.timezone.utc)).strftime("%Y-%m-%dT%H:%M:%SZ"),
    }


def parse_releases(data: list[dict]) -> list[Release]:
    return [Release(item["version"], int(item["milestone"]),
                    dt.datetime.fromtimestamp(item["time"] / 1000, dt.timezone.utc).date())
            for item in data]


def fetch_releases(channel: str, count: int = 60) -> list[dict]:
    url = f"{DASHBOARD}?channel={channel}&platform={DASHBOARD_PLATFORM}&num={count}&offset=0"
    request = urllib.request.Request(url, headers={"User-Agent": "vietbrowser-release-check"})
    try:
        with urllib.request.urlopen(request, timeout=30) as response:
            return json.load(response)
    except (OSError, ValueError) as error:
        raise CurrencyError(f"cannot read the release dashboard ({url}): {error}") from error


def supported_milestones(releases: list[Release]) -> set[int]:
    """Milestones the channel still updates.

    A milestone is out of support once a newer milestone has a release
    published after the milestone's own last release. (At a milestone change
    both are updated for a few days.)
    """
    last = {}
    for release in releases:
        last[release.milestone] = max(last.get(release.milestone, release.published),
                                      release.published)
    return {m for m, when in last.items()
            if not any(other > m and any(r.milestone == other and r.published > when
                                         for r in releases) for other in last)}


def check(record: dict, releases: list[Release], today: dt.date) -> list[Result]:
    releases = [r for r in releases if r.published <= today]
    version = record["chromium_version"]
    channel = record["chromium_channel"]
    key = version_key(version)
    milestone = key[0]
    published = {r.version: r for r in releases}
    results = []

    # Built from a released version of the tracked channel.
    ours = published.get(version)
    findings = []
    if not ours:
        findings.append({"problem": "not a published release", "version": version,
                         "channel": channel})
    elif ours.branch != record["chromium_branch"]:
        findings.append({"problem": "branch does not match", "version": version,
                         "record_branch": record["chromium_branch"], "branch": ours.branch})
    results.append(Result(
        "release-record", not findings,
        f"Chromium {version}, branch {record['chromium_branch']}, channel {channel}"
        + ("" if not findings else ": not a published release of the channel"
           if not ours else ": the branch does not match the release"), findings))

    # Release blocked when security fixes are missing.
    deadline = today - dt.timedelta(days=SECURITY_DAYS)
    missing = sorted((r for r in releases
                      if r.milestone == milestone and r.key > key and r.published < deadline),
                     key=lambda r: r.key)
    newer = sorted((r for r in releases if r.milestone == milestone and r.key > key),
                   key=lambda r: r.key)
    results.append(Result(
        "security-fixes", not missing,
        (f"missing {', '.join(r.version for r in missing)}, published more than "
         f"{SECURITY_DAYS} days ago" if missing else
         f"no release of branch {key[2]} is missing for more than {SECURITY_DAYS} days"
         + (f" (newer, within the {SECURITY_DAYS} days: "
            f"{', '.join(r.version for r in newer)})" if newer else "")),
        [{"missing": r.version, "published": r.published.isoformat(),
          "days_ago": (today - r.published).days} for r in missing]))

    # Supported branch only.
    supported = supported_milestones(releases)
    if not supported:
        raise CurrencyError(f"the dashboard lists no {channel} releases")
    oldest = min(supported)
    oldest_branch = max((r for r in releases if r.milestone == oldest), key=lambda r: r.key).branch
    ok = milestone in supported
    results.append(Result(
        "supported-branch", ok,
        (f"M{milestone} (branch {key[2]}) is supported on {channel}" if ok else
         f"M{milestone} (branch {key[2]}) no longer gets {channel} releases; the oldest "
         f"supported branch is M{oldest} (branch {oldest_branch})"),
        [] if ok else [{"branch": key[2], "milestone": milestone,
                        "oldest_supported_milestone": oldest,
                        "oldest_supported_branch": oldest_branch}]))
    return results


def load_record(target: str, src: Path) -> dict:
    path = src / "out" / target / RECORD_NAME
    if not path.exists():
        raise CurrencyError(f"no release record at {path} (run: currency.py record "
                            f"--target {target})")
    return json.loads(path.read_text())


def run_check(target: str, src: Path, releases_file: Path | None,
              today: dt.date | None) -> list[Result]:
    record = load_record(target, src)
    data = (json.loads(releases_file.read_text()) if releases_file
            else fetch_releases(record["chromium_channel"]))
    return check(record, parse_releases(data), today or dt.date.today())


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["record", "check"])
    parser.add_argument("--target", default="linux-dev")
    parser.add_argument("--releases", type=Path)
    parser.add_argument("--today", type=dt.date.fromisoformat)
    args = parser.parse_args(argv)
    src = chromium_root() / "src"
    try:
        if args.command == "record":
            record = make_record(args.target, src)
            path = src / "out" / args.target / RECORD_NAME
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(json.dumps(record, indent=2) + "\n")
            print(f"release record: {path}")
            print(f"  VietBrowser {record['vietbrowser_version']}, Chromium "
                  f"{record['chromium_version']} (branch {record['chromium_branch']}, "
                  f"{record['chromium_channel']}), commit {record['vietbrowser_commit']}")
            return 0
        results = run_check(args.target, src, args.releases, args.today)
    except (CurrencyError, OSError, KeyError, ValueError) as error:
        print(f"currency.py: {error}", file=sys.stderr)
        return 2
    for result in results:
        print(f"{'PASS' if result.passed else 'FAIL'}  {result.check}: {result.summary}")
    return 0 if all(r.passed for r in results) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
