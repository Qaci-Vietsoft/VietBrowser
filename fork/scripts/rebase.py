#!/usr/bin/env python3
"""Move the fork to another Chromium release (task 5.2, design D2 and D3).

Used both for a security update (a newer release of the same branch) and for a
rebase (the next major on the tracked channel). The runbook is
docs/development/fork-maintenance.md.

  rebase.py status
      the pinned release, the newest release of the tracked channel, and
      which of the two is due
  rebase.py run (--version V | --latest) [--skip-sync] [--target-os OS ...]
      1. unapply  take the overlay off the checkout: reverse the patches and
                  restore the catalogs rebranded in place. Stops, and puts the
                  overlay back, if any other change is left in the checkout
                  (work that is in no patch yet).
      2. pin      write fork/chromium.version for V, from the release dashboard
      3. sync     fork/scripts/sync.py (gclient sync and hooks, in the container)
      4. patches  apply every patch in series order; a patch that does not
                  apply cleanly is applied with --reject, so its other hunks go
                  in and each rejected hunk is left in a .rej file beside the
                  file; the run goes on with the next patch
      5. brand    if no hunk was rejected, fork/scripts/apply.py (branding,
                  footprint)
      Writes a JSON report with each step's time to
      $VB_CHROMIUM_ROOT/logs/rebase-<time>.json.
  rebase.py refresh PATCH
      after fixing rejected hunks in the checkout, rewrite PATCH's diff from the
      checkout (the files it already lists), keeping its header

Exit status: 0 on success, 1 if hunks were rejected or a step failed, 2 on
errors (nothing changed, or the overlay was put back).
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import re
import subprocess
import sys
import time
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPTS))
import apply  # noqa: E402
import currency  # noqa: E402
import rebrand  # noqa: E402

REPO = SCRIPTS.parents[1]
FORK = REPO / "fork"
PIN_FILE = FORK / "chromium.version"
REJECTED_RE = re.compile(r"^Applying patch (\S+) with (\d+) reject", re.MULTILINE)
HUNK_RE = re.compile(r"^Rejected hunk #(\d+)\.", re.MULTILINE)
MISSING_RE = re.compile(r"^error: (\S+): (?:does not exist in index|No such file or directory)",
                        re.MULTILINE)


class RebaseError(Exception):
    pass


def git(repo: Path, *args: str) -> subprocess.CompletedProcess:
    return subprocess.run(["git", "-C", str(repo), *args], capture_output=True, text=True)


def patch_repo(src: Path, patch: Path) -> Path:
    sub = apply.patch_repository(patch)
    return src / sub if sub else src


def repos(src: Path, series: list[Path]) -> list[Path]:
    return sorted({src} | {patch_repo(src, p) for p in series})


def modified(repo: Path) -> list[str]:
    status = git(repo, "status", "--porcelain", "--untracked-files=no").stdout
    return [line[3:] for line in status.splitlines() if line.strip()]


# ---------------------------------------------------------------- steps ----

def unapply(src: Path, fork: Path = FORK) -> dict:
    """Takes the overlay off. Raises RebaseError, with the overlay back, if
    anything else is left changed."""
    series = apply.read_series(fork)
    reversed_patches = []
    for patch in reversed(series):
        repo = patch_repo(src, patch)
        if git(repo, "apply", "--reverse", "--check", str(patch)).returncode == 0:
            result = git(repo, "apply", "--reverse", "--whitespace=nowarn", str(patch))
            if result.returncode != 0:
                raise RebaseError(f"cannot reverse {patch.name}: {result.stderr.strip()}")
            reversed_patches.append(patch.name)
    cfg = rebrand.load_config(fork)
    branded = set(cfg.get("copy", {}).values())  # Chromium files branding replaces
    branded |= {f for item in rebrand.in_place(src, cfg, True, set())
                for f in item["changed_files"]}
    restored = sorted(branded & set(modified(src)))
    for start in range(0, len(restored), 200):
        result = git(src, "checkout", "HEAD", "--", *restored[start:start + 200])
        if result.returncode != 0:
            raise RebaseError(f"cannot restore rebranded catalogs: {result.stderr.strip()}")
    left = {str(repo.relative_to(src)) if repo != src else ".": modified(repo)
            for repo in repos(src, series)}
    left = {repo: files for repo, files in left.items() if files}
    if left:
        report = apply.apply(src, fork, check=False)  # put the overlay back
        detail = "; ".join(f"{repo}: {', '.join(files[:10])}" for repo, files in left.items())
        raise RebaseError("the checkout has changes that are in no patch (overlay put back"
                          f"{'' if not report.failed_patch else ' except ' + report.failed_patch}"
                          f"): {detail}. Refresh the patch that should hold them "
                          "(rebase.py refresh PATCH), or discard them.")
    return {"patches_reversed": len(reversed_patches), "catalog_files_restored": len(restored)}


def find_release(version: str | None, channel: str) -> dict:
    releases = currency.fetch_releases(channel)
    if not releases:
        raise RebaseError(f"the release dashboard lists no {channel} releases")
    if version is None:
        return max(releases, key=lambda r: r["time"])
    for release in releases:
        if release["version"] == version:
            return release
    raise RebaseError(f"{version} is not among the last {len(releases)} {channel} releases")


def write_pin(release: dict, channel: str, pin_file: Path = PIN_FILE) -> dict:
    version = release["version"]
    published = dt.datetime.fromtimestamp(release["time"] / 1000, dt.timezone.utc).date()
    lines = pin_file.read_text().splitlines()
    comments = [line for line in lines if line.startswith("#")]
    values = {"version": version, "branch": version.split(".")[2], "channel": channel,
              "date": published.isoformat(), "commit": release["hashes"]["chromium"]}
    pin_file.write_text("\n".join(comments + [f"{k}={v}" for k, v in values.items()]) + "\n")
    return values


def apply_with_rejects(src: Path, fork: Path = FORK) -> list[dict]:
    results = []
    for patch in apply.read_series(fork):
        repo = patch_repo(src, patch)
        if git(repo, "apply", "--check", str(patch)).returncode == 0:
            git(repo, "apply", "--whitespace=nowarn", str(patch))
            results.append({"patch": patch.name, "result": "applied"})
            continue
        if git(repo, "apply", "--reverse", "--check", str(patch)).returncode == 0:
            results.append({"patch": patch.name, "result": "already applied"})
            continue
        attempt = git(repo, "apply", "--reject", "--whitespace=nowarn", str(patch))
        output = attempt.stderr + attempt.stdout
        rejected = []
        for match in REJECTED_RE.finditer(output):
            following = output[match.end():]
            nxt = REJECTED_RE.search(following)
            hunks = HUNK_RE.findall(following[:nxt.start()] if nxt else following)
            rejected.append({"file": match.group(1), "hunks": [int(h) for h in hunks],
                             "rej": match.group(1) + ".rej"})
        missing = MISSING_RE.findall(output)
        results.append({"patch": patch.name, "result": "rejected hunks",
                        "files": rejected, "missing_files": missing,
                        "git": output.strip()[-2000:]})
    return results


def run(args: argparse.Namespace) -> int:
    root = currency.chromium_root()
    src = root / "src"
    pin = currency.read_key_values(PIN_FILE)
    channel = pin["channel"]
    steps: list[dict] = []
    report = {"from": pin["version"], "channel": channel, "steps": steps,
              "started": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")}
    log = root / "logs" / f"rebase-{time.strftime('%Y%m%d-%H%M%S')}.json"

    def step(name: str, fn):
        started = time.monotonic()
        print(f"== {name}", flush=True)
        try:
            result = fn()
        except Exception as error:
            steps.append({"step": name, "seconds": round(time.monotonic() - started, 1),
                          "error": str(error)})
            raise
        steps.append({"step": name, "seconds": round(time.monotonic() - started, 1),
                      "result": result})
        return result

    def finish(code: int) -> int:
        report["exit_code"] = code
        log.parent.mkdir(parents=True, exist_ok=True)
        log.write_text(json.dumps(report, indent=2) + "\n")
        for item in steps:
            print(f"   {item['step']:8} {item['seconds']:8.1f} s"
                  + (f"  error: {item['error']}" if "error" in item else ""))
        print(f"report: {log}")
        return code

    try:
        release = find_release(None if args.latest else args.version, channel)
        report["to"] = release["version"]
        print(f"rebase {pin['version']} -> {release['version']} ({channel})")
        step("unapply", lambda: unapply(src))
        step("pin", lambda: write_pin(release, channel))
        if not args.skip_sync:
            def sync():
                command = [sys.executable, str(SCRIPTS / "sync.py")]
                for os_name in args.target_os:
                    command += ["--target-os", os_name]
                if subprocess.run(command).returncode != 0:
                    raise RebaseError("sync.py failed (see its output above)")
                return {"synced": release["version"]}
            step("sync", sync)
        patches = step("patches", lambda: apply_with_rejects(src))
        rejected = [p for p in patches if p["result"] == "rejected hunks"]
        report["rejected"] = rejected
        for item in rejected:
            print(f"REJECTED {item['patch']}:")
            for f in item["files"]:
                print(f"   {f['file']}: hunks {', '.join(map(str, f['hunks']))} -> {f['rej']}")
            for f in item["missing_files"]:
                print(f"   {f}: file not found")
        if rejected:
            print(f"{len(rejected)} patches have rejected hunks. Fix them in the checkout, "
                  "run rebase.py refresh PATCH for each, then apply.py.")
            return finish(1)

        def brand():
            result = apply.apply(src, FORK, check=False)
            if result.failed_patch:
                raise RebaseError(f"{result.failed_patch} does not apply: {result.failure}")
            return result.footprint()
        footprint = step("brand", brand)
        report["footprint"] = footprint
        print(f"footprint: {footprint['patches']} patches, {footprint['patched_files']} patched "
              f"files, +{footprint['lines_added']} -{footprint['lines_removed']} lines, "
              f"{footprint['chromium_files_touched']} Chromium files touched")
        return finish(0)
    except (RebaseError, currency.CurrencyError, apply.ApplyError, rebrand.BrandingError,
            OSError, KeyError) as error:
        print(f"rebase.py: {error}", file=sys.stderr)
        return finish(2)


def status() -> int:
    pin = currency.read_key_values(PIN_FILE)
    newest = find_release(None, pin["channel"])
    ours, theirs = currency.version_key(pin["version"]), currency.version_key(newest["version"])
    print(f"pinned  {pin['version']} (branch {pin['branch']}, {pin['channel']}, {pin['date']})")
    print(f"newest  {newest['version']} on {pin['channel']}")
    if theirs == ours:
        print("up to date")
    elif theirs[0] == ours[0]:
        print(f"security update due: rebase.py run --version {newest['version']}")
    else:
        print(f"rebase due (M{ours[0]} -> M{theirs[0]}): rebase.py run --version "
              f"{newest['version']}")
    return 0


def refresh(patch: Path, src: Path | None = None) -> int:
    src = src or currency.chromium_root() / "src"
    text = patch.read_text()
    header = text[:text.index("diff --git ")]
    files = re.findall(r"^diff --git a/(\S+) b/", text, re.MULTILINE)
    repo = patch_repo(src, patch)
    git(repo, "add", "--intent-to-add", "--", *files)  # new files the patch adds
    diff = git(repo, "diff", "--", *files)
    if diff.returncode != 0 or diff.stdout.count("diff --git ") != len(files):
        raise RebaseError(f"{patch.name}: expected {len(files)} changed files in the checkout, "
                          f"found {diff.stdout.count('diff --git ')}")
    leftovers = sorted(str(p.relative_to(repo)) for p in repo.rglob("*.rej")
                       if str(p.relative_to(repo))[:-4] in files)
    if leftovers:
        raise RebaseError(f"{patch.name}: delete the .rej files once fixed: {', '.join(leftovers)}")
    patch.write_text(header + diff.stdout)
    print(f"{patch.name}: {len(files)} files rewritten from the checkout")
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("status")
    run_parser = sub.add_parser("run")
    which = run_parser.add_mutually_exclusive_group(required=True)
    which.add_argument("--version")
    which.add_argument("--latest", action="store_true")
    run_parser.add_argument("--skip-sync", action="store_true",
                            help="do not run sync.py (the checkout is already at the version)")
    run_parser.add_argument("--target-os", action="append", default=[],
                            help="passed to sync.py (default: its own default, linux)")
    refresh_parser = sub.add_parser("refresh")
    refresh_parser.add_argument("patch", type=Path)
    args = parser.parse_args(argv)
    try:
        if args.command == "status":
            return status()
        if args.command == "refresh":
            return refresh(args.patch)
        return run(args)
    except (RebaseError, currency.CurrencyError) as error:
        print(f"rebase.py: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
