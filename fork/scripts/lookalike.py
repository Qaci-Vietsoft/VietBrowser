#!/usr/bin/env python3
"""Vietnamese lookalike list: generation of the top-domain patch
(add-scam-and-login-protection, task 3.2, design D3; spec phishing-protection,
"Lookalikes of Vietnamese sites warned about").

fork/lookalike/vn-domains.json holds the Vietnamese sites with their category,
source and review date (task 3.1). The categories named under "in_build" go
into the browser; the others wait for the owner's decision on the list's
scope. For those sites this script:

  1. inserts them into Chromium's top-domain list, domains.list, at the end of
     its top bucket (the part before ###END_TOP_BUCKET###), so that their
     lookalikes are checked like those of the most visited sites. A site that
     is already in the list elsewhere is moved into the top bucket;
  2. writes the compiled list of protected sites,
     fork/src/vietbrowser/components/lookalikes/protected_domains.cc, which
     patch 0027 uses to warn about plain-ASCII lookalikes of these sites
     (Chromium compares skeletons with top domains only for names with
     non-ASCII characters);
  3. after make_top_domain_skeletons has regenerated domains.skeletons in the
     checkout, writes both files' changes as one patch,
     fork/patches/0026-lookalike-vietnamese-sites-in-top-domains.patch.

Usage:
  lookalike.py generate [--src DIR]   steps 1 and 2: domains.list is rebuilt
                                      from the checkout's committed copy, so
                                      running it again changes nothing
  lookalike.py skeletons [--src DIR] [--out OUT]
                                      runs OUT/make_top_domain_skeletons
                                      (build it first:
                                      build.py linux-dev make_top_domain_skeletons)
  lookalike.py patch [--src DIR]      step 3
  lookalike.py check [--src DIR]      fails (exit 1) when the compiled list or
                                      the patch does not match the list; with
                                      no checkout it checks the compiled list
                                      and the patch file only

On a Chromium update, run generate, skeletons and patch again: the skeletons
depend on the ICU version, as Chromium's README for the list says.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parent
FORK = SCRIPTS.parent
LIST_FILE = FORK / "lookalike" / "vn-domains.json"
COMPILED = FORK / "src" / "vietbrowser" / "components" / "lookalikes" / "protected_domains.cc"
PATCH_NAME = "0026-lookalike-vietnamese-sites-in-top-domains.patch"
PATCH = FORK / "patches" / PATCH_NAME

TOP_DOMAINS = "components/url_formatter/spoof_checks/top_domains"
DOMAINS_LIST = f"{TOP_DOMAINS}/domains.list"
DOMAINS_SKELETONS = f"{TOP_DOMAINS}/domains.skeletons"
# make_top_domain_skeletons also rewrites these; they must not change.
OTHER_SKELETONS = (f"{TOP_DOMAINS}/idn_test_domains.skeletons",
                   f"{TOP_DOMAINS}/test_domains.skeletons")
TOP_BUCKET_END = "###END_TOP_BUCKET###"
BLOCK_START = "# VietBrowser: Vietnamese sites"
BLOCK_END = "# End of VietBrowser's Vietnamese sites."

DOMAIN_RE = re.compile(r"^[a-z0-9]([a-z0-9-]*[a-z0-9])?(\.[a-z0-9]([a-z0-9-]*[a-z0-9])?)+$")


class LookalikeError(Exception):
    pass


def load_list(path: Path = LIST_FILE) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def selected_domains(data: dict) -> list[str]:
    """The registrable domains of the categories in the build, sorted."""
    in_build = data.get("in_build", {}).get("categories")
    if not in_build:
        raise LookalikeError("vn-domains.json has no in_build.categories")
    known = {entry["category"] for entry in data["domains"]}
    unknown = sorted(set(in_build) - known)
    if unknown:
        raise LookalikeError(f"in_build names unknown categories: {', '.join(unknown)}")
    domains = []
    for entry in data["domains"]:
        if entry["category"] not in in_build:
            continue
        domain = entry["domain"]
        if not DOMAIN_RE.match(domain):
            raise LookalikeError(f"not a lowercase ASCII domain: {domain!r}")
        for field in ("source", "reviewed"):
            if not entry.get(field):
                raise LookalikeError(f"{domain} has no {field}")
        domains.append(domain)
    duplicates = sorted({d for d in domains if domains.count(d) > 1})
    if duplicates:
        raise LookalikeError(f"listed twice: {', '.join(duplicates)}")
    return sorted(domains)


def domains_list_with(upstream: str, domains: list[str]) -> str:
    """Chromium's domains.list with `domains` at the end of its top bucket.

    Any line already naming one of the domains is removed first, so a site
    Chromium lists below the top bucket moves up, and one it lists in the top
    bucket appears once."""
    lines = upstream.splitlines()
    if lines.count(TOP_BUCKET_END) != 1:
        raise LookalikeError(f"domains.list must have exactly one {TOP_BUCKET_END} line")
    if any(line.startswith(BLOCK_START) for line in lines):
        raise LookalikeError("domains.list already has VietBrowser's block: use the committed copy")
    wanted = set(domains)
    kept = [line for line in lines if line.strip() not in wanted]
    end = kept.index(TOP_BUCKET_END)
    block = [f"{BLOCK_START} (fork/lookalike/vn-domains.json, "
             "generated by fork/scripts/lookalike.py)."]
    block += domains
    block += [BLOCK_END]
    return "\n".join(kept[:end] + block + kept[end:]) + "\n"


def compiled_list(domains: list[str]) -> str:
    entries = "\n".join(f'    "{d}",' for d in domains)
    return f"""// Generated by fork/scripts/lookalike.py from fork/lookalike/vn-domains.json.
// Do not edit: run `lookalike.py generate` (add-scam-and-login-protection,
// task 3.2, design D3).

#include "vietbrowser/components/lookalikes/protected_domains.h"

#include <algorithm>
#include <array>

namespace vietbrowser::lookalikes {{

namespace {{

// Sorted, for binary search.
constexpr auto kProtectedVietnameseDomains = std::to_array<std::string_view>({{
{entries}
}});

static_assert(std::ranges::is_sorted(kProtectedVietnameseDomains));

}}  // namespace

base::span<const std::string_view> ProtectedVietnameseDomains() {{
  return kProtectedVietnameseDomains;
}}

bool IsProtectedVietnameseDomain(std::string_view domain_and_registry) {{
  return std::ranges::binary_search(kProtectedVietnameseDomains,
                                    domain_and_registry);
}}

}}  // namespace vietbrowser::lookalikes
"""


PATCH_HEADER = """VietBrowser patch 0026: lookalikes: Vietnamese banks and e-wallets in the top domains

Purpose:    Chromium warns about sites whose names imitate the sites of its
            top-domain list, which has no Vietnamese bank or e-wallet. This
            adds the {count} sites of fork/lookalike/vn-domains.json whose
            categories are in the build ({categories}) at the end of the
            list's top bucket, the part whose imitations get a full-page
            warning, and the skeletons Chromium compiles from it.
            GENERATED: do not edit. Run fork/scripts/lookalike.py generate,
            skeletons and patch (again after each Chromium update, since the
            skeletons depend on the ICU version).
Files:      {list_file} (the sites, in one block
            before ###END_TOP_BUCKET###); {skeletons_file} (regenerated by
            make_top_domain_skeletons)
Capability: phishing-protection/lookalikes-of-vietnamese-sites-warned-about
            (add-scam-and-login-protection, design D3)

"""


def git(src: Path, *args: str) -> str:
    return subprocess.run(["git", "-C", str(src), *args], check=True,
                          capture_output=True, text=True).stdout


def committed_domains_list(src: Path) -> str:
    return git(src, "show", f"HEAD:{DOMAINS_LIST}")


def patch_text(src: Path, data: dict) -> str:
    changed = git(src, "diff", "--name-only", "--", *OTHER_SKELETONS).split()
    if changed:
        raise LookalikeError("make_top_domain_skeletons changed files it should not: "
                             + ", ".join(changed))
    diff = git(src, "diff", "--", DOMAINS_LIST, DOMAINS_SKELETONS)
    if f"+++ b/{DOMAINS_SKELETONS}" not in diff:
        raise LookalikeError("domains.skeletons is unchanged: run `lookalike.py skeletons` first")
    header = PATCH_HEADER.format(
        count=len(selected_domains(data)),
        categories=", ".join(data["in_build"]["categories"]),
        list_file=DOMAINS_LIST, skeletons_file=DOMAINS_SKELETONS)
    return header + diff


def domains_in_patch(text: str) -> list[str]:
    """The domains the patch adds to domains.list, in order."""
    added, in_list, in_block = [], False, False
    for line in text.splitlines():
        if line.startswith("+++ b/"):
            in_list = line == f"+++ b/{DOMAINS_LIST}"
            continue
        if not in_list or not line.startswith("+"):
            continue
        content = line[1:]
        if content.startswith(BLOCK_START):
            in_block = True
        elif content == BLOCK_END:
            in_block = False
        elif in_block:
            added.append(content)
    return added


def skeleton_rows(text: str) -> dict[str, list[str]]:
    """Skeleton rows the patch adds to domains.skeletons, by domain."""
    rows: dict[str, list[str]] = {}
    in_file = False
    for line in text.splitlines():
        if line.startswith("+++ b/"):
            in_file = line == f"+++ b/{DOMAINS_SKELETONS}"
            continue
        if in_file and line.startswith("+") and not line.startswith("+#"):
            columns = [c.strip() for c in line[1:].split(",")]
            rows.setdefault(columns[-1], []).append(line[1:])
    return rows


def check(data: dict, src: Path | None) -> list[str]:
    problems = []
    domains = selected_domains(data)
    if not COMPILED.exists() or COMPILED.read_text() != compiled_list(domains):
        problems.append(f"{COMPILED.relative_to(FORK.parent)} is out of date: run lookalike.py generate")
    if not PATCH.exists():
        problems.append(f"{PATCH_NAME} is missing: run lookalike.py generate, skeletons and patch")
        return problems
    text = PATCH.read_text()
    if domains_in_patch(text) != domains:
        problems.append(f"{PATCH_NAME} does not add the listed domains: run generate, skeletons and patch")
    rows = skeleton_rows(text)
    missing = [d for d in domains if d not in rows]
    if missing:
        problems.append(f"{PATCH_NAME} has no skeleton for: {', '.join(missing)}")
    if src is not None:
        try:
            current = patch_text(src, data)
        except (LookalikeError, subprocess.CalledProcessError) as error:
            problems.append(f"checkout: {error}")
        else:
            if current != text:
                problems.append(f"{PATCH_NAME} differs from the checkout's changes: run lookalike.py patch")
    return problems


def default_src() -> Path | None:
    root = os.environ.get("VB_CHROMIUM_ROOT")
    return Path(root) / "src" if root else None


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("action", choices=["generate", "skeletons", "patch", "check"])
    parser.add_argument("--src", type=Path, default=default_src(),
                        help="Chromium src directory (default: $VB_CHROMIUM_ROOT/src)")
    parser.add_argument("--out", default="out/linux-dev",
                        help="build directory with make_top_domain_skeletons, relative to --src")
    args = parser.parse_args(argv)
    try:
        data = load_list()
        if args.action == "check":
            problems = check(data, args.src if args.src and args.src.exists() else None)
            for problem in problems:
                print(f"FAIL {problem}")
            if not problems:
                print(f"PASS {len(selected_domains(data))} protected sites; "
                      f"compiled list and {PATCH_NAME} match vn-domains.json")
            return 1 if problems else 0
        if args.src is None:
            raise LookalikeError("no checkout: set VB_CHROMIUM_ROOT or pass --src")
        if args.action == "generate":
            domains = selected_domains(data)
            new_list = domains_list_with(committed_domains_list(args.src), domains)
            (args.src / DOMAINS_LIST).write_text(new_list)
            COMPILED.parent.mkdir(parents=True, exist_ok=True)
            COMPILED.write_text(compiled_list(domains))
            print(f"{len(domains)} sites written to {DOMAINS_LIST} and "
                  f"{COMPILED.relative_to(FORK.parent)}")
            print("next: build make_top_domain_skeletons, then lookalike.py skeletons and patch")
        elif args.action == "skeletons":
            tool = args.src / args.out / "make_top_domain_skeletons"
            if not tool.exists():
                raise LookalikeError(f"{tool} not built: build.py linux-dev make_top_domain_skeletons")
            subprocess.run([str(tool)], check=True, cwd=args.src / args.out)
        elif args.action == "patch":
            PATCH.write_text(patch_text(args.src, data))
            print(f"wrote {PATCH.relative_to(FORK.parent)}")
        return 0
    except LookalikeError as error:
        print(f"lookalike.py: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
