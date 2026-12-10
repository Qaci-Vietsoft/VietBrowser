#!/usr/bin/env python3
"""Apply the VietBrowser overlay to a Chromium checkout (task 2.1, design D2).

Steps, in order, each idempotent:
  1. link    $SRC/vietbrowser -> fork/src/vietbrowser (a symlink)
  2. patches apply fork/patches/*.patch in the order of fork/patches/series;
             a patch that is already applied is skipped; a patch that does not
             apply stops the run, names the patch and shows git's report, and
             leaves the checkout as it was before that patch. A patch for one
             of Chromium's submodules (for example DevTools,
             third_party/devtools-frontend/src) names it in its header with a
             line "Repository: <path>", and is applied inside it.
  3. brand   from fork/branding/branding.json:
             copy     files listed under "copy" replace Chromium's, only when
                      their content differs (none at present);
             mirror   Chromium branding folders are copied to VietBrowser
                      folders, with fork/branding/overrides applied;
             strings  VietBrowser product-string catalogs are generated from
                      Chromium's (see rebrand.py).
             mirror and strings only add new files; Chromium's stay untouched.
             in_place_strings  Chromium's general catalogs (for example
                      generated_resources.grd) are rebranded where they are,
                      starting from the checkout's committed files each time.

Usage:
  apply.py            apply the overlay to $VB_CHROMIUM_ROOT/src
  apply.py --check    change nothing; report what would happen and the patch
                      footprint (patches, Chromium files touched, lines)
  apply.py --json     print the report as JSON
Options for tests: --src DIR (a Chromium-like git checkout), --fork DIR.

Exit status: 0 on success, 1 if a patch does not apply or a check fails.
"""

from __future__ import annotations

import argparse
import filecmp
import json
import os
import shutil
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

import rebrand

SCRIPTS = Path(__file__).resolve().parent
REPO = SCRIPTS.parents[1]
LINK_NAME = "vietbrowser"


class ApplyError(Exception):
    pass


@dataclass
class Report:
    link: str = ""
    patches: list[dict] = field(default_factory=list)
    branding: list[dict] = field(default_factory=list)
    generated: list[dict] = field(default_factory=list)
    failed_patch: str | None = None
    failure: str = ""
    check: bool = False

    def footprint(self) -> dict:
        files = sorted({f for p in self.patches for f in p["files"]})
        branded = sorted(b["dest"] for b in self.branding)
        in_place = {f for g in self.generated if g["kind"] == "in_place" for f in g["changed_files"]}
        return {
            "patches": len(self.patches),
            "patched_files": len(files),
            "lines_added": sum(p["added"] for p in self.patches),
            "lines_removed": sum(p["removed"] for p in self.patches),
            "branding_files": len(branded),
            "generated_files": sum(g["files"] for g in self.generated if g["kind"] != "in_place"),
            "rebranded_in_place": sum(g["files"] for g in self.generated if g["kind"] == "in_place"),
            # Every Chromium file that differs from Chromium's: patched,
            # replaced by branding, or rebranded in place.
            "chromium_files_touched": len(set(files) | set(branded) | in_place),
        }


def git(src: Path, *args: str, check: bool = False) -> subprocess.CompletedProcess:
    return subprocess.run(["git", "-C", str(src), *args], capture_output=True, text=True, check=check)


def read_series(fork: Path) -> list[Path]:
    series = fork / "patches" / "series"
    if not series.exists():
        return []
    names = []
    for raw in series.read_text(encoding="utf-8").splitlines():
        line = raw.split("#", 1)[0].strip()
        if line:
            names.append(fork / "patches" / line)
    missing = [str(p) for p in names if not p.exists()]
    if missing:
        raise ApplyError(f"patches listed in series but missing: {', '.join(missing)}")
    return names


def patch_repository(patch: Path) -> str:
    """The submodule a patch applies to (its "Repository:" header line), or ""."""
    for line in patch.read_text(encoding="utf-8").splitlines():
        if line.startswith("diff --git"):
            break
        if line.startswith("Repository:"):
            return line.split(":", 1)[1].strip().strip("/")
    return ""


def numstat(repo: Path, patch: Path, prefix: str = "") -> tuple[list[str], int, int]:
    result = git(repo, "apply", "--numstat", str(patch))
    if result.returncode != 0:
        raise ApplyError(f"cannot read {patch.name}: {result.stderr.strip()}")
    files, added, removed = [], 0, 0
    for line in result.stdout.splitlines():
        a, r, name = line.split("\t", 2)
        files.append(prefix + name)
        added += int(a) if a.isdigit() else 0
        removed += int(r) if r.isdigit() else 0
    return files, added, removed


def step_link(src: Path, fork: Path, check: bool) -> str:
    target = (fork / "src" / LINK_NAME).resolve()
    link = src / LINK_NAME
    if not target.is_dir():
        raise ApplyError(f"{target} does not exist")
    if link.is_symlink():
        if Path(os.readlink(link)) == target:
            return "unchanged"
        if check:
            return f"would relink (now -> {os.readlink(link)})"
        link.unlink()
    elif link.exists():
        raise ApplyError(f"{link} exists and is not a symlink; remove it or check the checkout")
    if check:
        return "would link"
    link.symlink_to(target, target_is_directory=True)
    return "linked"


def step_patches(src: Path, fork: Path, check: bool, report: Report) -> None:
    for patch in read_series(fork):
        sub = patch_repository(patch)
        repo = src / sub if sub else src
        if sub and not (repo / ".git").exists():
            raise ApplyError(f"{patch.name} is for {sub}, which is not a git repository in the checkout")
        files, added, removed = numstat(repo, patch, f"{sub}/" if sub else "")
        entry = {"patch": patch.name, "files": files, "added": added, "removed": removed}
        if sub:
            entry["repository"] = sub
        forward = git(repo, "apply", "--check", str(patch))
        if forward.returncode == 0:
            if not check:
                git(repo, "apply", "--whitespace=nowarn", str(patch), check=True)
            entry["state"] = "would apply" if check else "applied"
        elif git(repo, "apply", "--reverse", "--check", str(patch)).returncode == 0:
            entry["state"] = "already applied"
        else:
            entry["state"] = "does not apply"
            report.patches.append(entry)
            report.failed_patch = patch.name
            detail = git(repo, "apply", "--check", "--verbose", str(patch))
            report.failure = (forward.stderr + detail.stdout + detail.stderr).strip()
            return
        report.patches.append(entry)


def step_branding(src: Path, fork: Path, check: bool, report: Report) -> None:
    cfg = rebrand.load_config(fork)
    patched = {f for p in report.patches for f in p["files"]}
    for source_name, dest_name in cfg.get("copy", {}).items():
        source = fork / "branding" / source_name
        dest = src / dest_name
        if not source.exists():
            raise ApplyError(f"branding file {source} is missing")
        if dest_name in patched:
            raise ApplyError(f"{dest_name} is both patched and replaced by branding; use one")
        if dest.exists() and filecmp.cmp(source, dest, shallow=False):
            state = "unchanged"
        elif check:
            state = "would copy"
        else:
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, dest)
            state = "copied"
        report.branding.append({"source": source_name, "dest": dest_name, "state": state})
    try:
        for m in rebrand.mirror(src, fork, cfg, check):
            report.generated.append({"kind": "mirror", "path": m["to"], **m})
        for s in rebrand.strings(src, cfg, check):
            report.generated.append({"kind": "strings", "path": s["to"], **s})
        for s in rebrand.in_place(src, cfg, check, patched):
            report.generated.append({"kind": "in_place", "path": s["catalog"], **s})
    except rebrand.BrandingError as error:
        raise ApplyError(str(error)) from error


def apply(src: Path, fork: Path, check: bool) -> Report:
    if not (src / ".git").exists():
        raise ApplyError(f"{src} is not a git checkout")
    report = Report(check=check)
    report.link = step_link(src, fork, check)
    step_patches(src, fork, check, report)
    if report.failed_patch is None:
        step_branding(src, fork, check, report)
    return report


def default_src() -> Path:
    root = os.environ.get("VB_CHROMIUM_ROOT")
    if not root:
        raise ApplyError("VB_CHROMIUM_ROOT is not set (or pass --src)")
    return Path(root).expanduser().resolve() / "src"


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--src", type=Path)
    parser.add_argument("--fork", type=Path, default=REPO / "fork")
    args = parser.parse_args(argv)
    try:
        src = (args.src or default_src()).resolve()
        report = apply(src, args.fork.resolve(), args.check)
    except (ApplyError, subprocess.CalledProcessError) as error:
        print(f"apply.py: {error}", file=sys.stderr)
        return 1

    if args.json:
        print(json.dumps({"link": report.link, "patches": report.patches,
                          "branding": report.branding, "generated": report.generated,
                          "failed_patch": report.failed_patch,
                          "footprint": report.footprint()}, indent=2))
    else:
        print(f"link      {LINK_NAME}: {report.link}")
        for p in report.patches:
            print(f"patch     {p['patch']}: {p['state']} ({len(p['files'])} files, +{p['added']} -{p['removed']})")
        for b in report.branding:
            print(f"branding  {b['dest']}: {b['state']}")
        verb = "would write" if report.check else "written"
        for g in report.generated:
            extra = (f", {g['overridden']} overridden, {g['removed']} removed" if g["kind"] == "mirror"
                     else f", {g['messages_changed']}/{g['messages']} messages rebranded")
            label = "rebranded" if g["kind"] == "in_place" else "generated"
            print(f"{label:9} {g['path']}: {g['files']} files, {g['written']} {verb}{extra}")
        fp = report.footprint()
        print(f"footprint {fp['patches']} patches, {fp['patched_files']} patched files, "
              f"+{fp['lines_added']} -{fp['lines_removed']} lines, {fp['branding_files']} branding files, "
              f"{fp['chromium_files_touched']} Chromium files touched, "
              f"{fp['generated_files']} generated files, "
              f"{fp['rebranded_in_place']} Chromium string files rebranded in place")
    if report.failed_patch:
        print(f"apply.py: {report.failed_patch} does not apply; stopped. git says:\n{report.failure}",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
