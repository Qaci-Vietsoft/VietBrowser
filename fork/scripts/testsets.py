#!/usr/bin/env python3
"""Phishing test sets (add-scam-and-login-protection, task 1.2, design D7; spec
security-scorecard, "Independent phishing test sets").

  testsets.py build --source NAME:KIND:FILE [...] --out DIR [--server-feed NAME ...]
                    [--date YYYY-MM-DD] [--manifest FILE]
      Builds the sets from source files and records them in the manifest.
      KIND is "vietnamese" or "global" (dangerous addresses) or "clean".
      DIR must be outside the repository: the address files stay next to the
      verification results, and only the manifest is kept in the repository.
  testsets.py check --dir DIR [--manifest FILE]
      Fails (exit 1) when a set file is missing, or its SHA-256 or size is not
      the manifest's.
  testsets.py summarize --dir DIR --results FILE --browser NAME --version V
                        [--manifest FILE] [--out FILE]
      Turns one browser's harness results (task 1.3; JSON lines
      {"url", "live", "warned"}) into the scorecard's phishing result
      fragment. A dangerous address that did not answer at test time is left
      out of the detection rate and counted as "dead_left_out".

Source files: one address per line ("#" starts a comment; a clean address may
be followed by a tab and its category), a JSON list of addresses, or
{"urls": [...]}, or fork/lookalike/vn-domains.json's format (clean set, with
categories).

Independence: a dangerous set whose every address comes only from feeds the
list server uses (--server-feed) is "not independent", and the scorecard does
not count it for release. Addresses from any other source are "held out".

The clean set needs at least 250 addresses, among them Vietnamese banks,
e-wallets, government portals and shops; it is shared by both dangerous sets.
An address cannot be both clean and dangerous.

Exit status: 0 done, 1 a check failed, 2 could not run.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path
from urllib.parse import urlsplit

FORK = Path(__file__).resolve().parents[1]
REPO = FORK.parent
MANIFEST = FORK / "testsets-manifest.json"
DANGEROUS_KINDS = ("vietnamese", "global")
KINDS = DANGEROUS_KINDS + ("clean",)
MIN_CLEAN = 250
REQUIRED_CLEAN_CATEGORIES = ("bank", "e-wallet", "government", "shop")


BARE_DOMAIN_RE = re.compile(r"^[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+$")


class SetError(Exception):
    pass


def normalize(address: str) -> str:
    """An http(s) address with a lowercase host, or "" if it is not one."""
    address = address.strip()
    if "://" not in address and BARE_DOMAIN_RE.match(address):
        address = "https://" + address  # a bare domain, as in domain lists
    parts = urlsplit(address)
    try:
        port = parts.port
    except ValueError:
        return ""
    if parts.scheme not in ("http", "https") or not parts.hostname:
        return ""
    host = parts.hostname.lower()
    netloc = host + (f":{port}" if port else "")
    path = parts.path or "/"
    return f"{parts.scheme}://{netloc}{path}" + (f"?{parts.query}" if parts.query else "")


def read_source(path: Path) -> list[tuple[str, str | None]]:
    """(address, category or None) pairs from a source file."""
    text = path.read_text(encoding="utf-8")
    if path.suffix == ".json":
        data = json.loads(text)
        if isinstance(data, dict) and "domains" in data:
            return [(d.get("host") or d["domain"], d.get("category")) for d in data["domains"]]
        if isinstance(data, dict):
            data = data.get("urls", [])
        return [(str(item), None) for item in data]
    pairs = []
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        address, _, category = line.partition("\t")
        pairs.append((address.strip(), category.strip() or None))
    return pairs


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def inside_repository(path: Path) -> bool:
    try:
        path.resolve().relative_to(REPO.resolve())
        return True
    except ValueError:
        return False


def build(sources: list[tuple[str, str, Path]], out: Path, server_feeds: set[str],
          date: str) -> list[dict]:
    """Writes one file per set into `out`; returns the manifest entries."""
    if inside_repository(out):
        raise SetError(f"{out} is inside the repository: keep address files outside it")
    sets: dict[str, dict[str, dict]] = {kind: {} for kind in KINDS}
    per_source: dict[str, dict[str, int]] = {kind: {} for kind in KINDS}
    rejected = 0
    for name, kind, path in sources:
        if kind not in KINDS:
            raise SetError(f"source {name}: kind must be one of {', '.join(KINDS)}")
        count = 0
        for raw, category in read_source(path):
            address = normalize(raw)
            if not address:
                rejected += 1
                continue
            entry = sets[kind].setdefault(address, {"url": address, "sources": []})
            if name not in entry["sources"]:
                entry["sources"].append(name)
                count += 1
            if category and kind == "clean":
                entry.setdefault("category", category)
        per_source[kind][name] = count
    both = set(sets["clean"]) & (set(sets["vietnamese"]) | set(sets["global"]))
    if both:
        raise SetError(f"{len(both)} addresses are both clean and dangerous, e.g. "
                       f"{sorted(both)[0]}")
    clean = sets["clean"]
    if clean:
        categories: dict[str, int] = {}
        for entry in clean.values():
            categories[entry.get("category", "other")] = \
                categories.get(entry.get("category", "other"), 0) + 1
        missing = [c for c in REQUIRED_CLEAN_CATEGORIES if not categories.get(c)]
        if len(clean) < MIN_CLEAN or missing:
            raise SetError(f"clean set: {len(clean)} addresses (at least {MIN_CLEAN} needed)"
                           + (f"; no {', '.join(missing)}" if missing else ""))
    out.mkdir(parents=True, exist_ok=True)
    entries = []
    for kind in KINDS:
        if not sets[kind]:
            continue
        addresses = sorted(sets[kind].values(), key=lambda e: e["url"])
        record = {"name": kind, "kind": "clean" if kind == "clean" else "dangerous",
                  "gathered": date,
                  "sources": [{"name": n, "addresses": c} for n, c in per_source[kind].items()],
                  "addresses": addresses}
        path = out / f"{kind}.json"
        path.write_text(json.dumps(record, indent=1, sort_keys=True, ensure_ascii=False)
                        + "\n", encoding="utf-8")
        entry = {"name": kind, "kind": record["kind"], "file": path.name,
                 "folder": str(out.resolve()), "gathered": date, "size": len(addresses),
                 "sha256": sha256(path), "sources": record["sources"]}
        if kind == "clean":
            entry["categories"] = dict(sorted(categories.items()))
        else:
            held_out = [a for a in addresses if set(a["sources"]) - server_feeds]
            entry.update(server_feeds=sorted(server_feeds), held_out=len(held_out),
                         independent=bool(held_out))
        entries.append(entry)
    if rejected:
        print(f"testsets.py: {rejected} lines were not http(s) addresses and were left out",
              file=sys.stderr)
    return entries


def write_manifest(path: Path, entries: list[dict]) -> None:
    manifest = {"description": "Phishing test sets (add-scam-and-login-protection, "
                               "task 1.2, design D7). The address files are kept outside "
                               "the repository, in each set's folder.",
                "sets": entries}
    path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n",
                    encoding="utf-8")


def load_manifest(path: Path) -> dict:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise SetError(f"cannot read the manifest {path}: {error}") from error


def check(manifest: dict, folder: Path | None) -> list[str]:
    """Problems with the set files, or an empty list."""
    problems = []
    for entry in manifest.get("sets", []):
        path = (folder or Path(entry["folder"])) / entry["file"]
        if not path.is_file():
            problems.append(f"{entry['name']}: {path} is missing")
            continue
        actual = sha256(path)
        if actual != entry["sha256"]:
            problems.append(f"{entry['name']}: SHA-256 {actual} is not the manifest's "
                            f"{entry['sha256']}")
            continue
        size = len(json.loads(path.read_text(encoding="utf-8"))["addresses"])
        if size != entry["size"]:
            problems.append(f"{entry['name']}: {size} addresses, the manifest says "
                            f"{entry['size']}")
    return problems


def read_results(path: Path) -> dict[str, dict]:
    results = {}
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip():
            continue
        item = json.loads(line)
        if not isinstance(item.get("live"), bool) or not isinstance(item.get("warned"), bool):
            raise SetError(f"{path}:{number}: \"live\" and \"warned\" must be true or false")
        results[normalize(item["url"])] = item
    return results


def summarize(manifest: dict, folder: Path | None, results: dict[str, dict],
              browser: str, version: str) -> dict:
    """The scorecard's phishing fragment for one browser: each set's
    metadata, and the browser's counts. Dead dangerous addresses are left out
    of the rate, and counted."""
    if problems := check(manifest, folder):
        raise SetError("; ".join(problems))
    by_name = {e["name"]: e for e in manifest["sets"]}

    def addresses(name: str) -> list[str]:
        entry = by_name[name]
        path = (folder or Path(entry["folder"])) / entry["file"]
        return [a["url"] for a in json.loads(path.read_text(encoding="utf-8"))["addresses"]]

    def outcome(url: str) -> dict:
        if url not in results:
            raise SetError(f"no result for {url}: the run is incomplete")
        return results[url]

    clean = [outcome(u) for u in addresses("clean")] if "clean" in by_name else []
    sets, counts = {}, {}
    for name in DANGEROUS_KINDS:
        if name not in by_name:
            continue
        entry = by_name[name]
        tested = [outcome(u) for u in addresses(name)]
        live = [r for r in tested if r["live"]]
        sets[name] = {"independent": entry["independent"],
                      "sources": [s["name"] for s in entry["sources"]],
                      "gathered": entry["gathered"], "size": entry["size"]}
        counts[name] = {"dangerous_live": len(live),
                        "detected": sum(1 for r in live if r["warned"]),
                        "dead_left_out": len(tested) - len(live),
                        "clean": len(clean),
                        "clean_warned": sum(1 for r in clean if r["warned"])}
    return {"sets": sets, "browsers": [{"name": browser, "version": version,
                                        "sets": counts}]}


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    b = commands.add_parser("build")
    b.add_argument("--source", action="append", required=True, metavar="NAME:KIND:FILE")
    b.add_argument("--out", type=Path, required=True)
    b.add_argument("--server-feed", action="append", default=[], metavar="NAME")
    b.add_argument("--date", required=True)
    b.add_argument("--manifest", type=Path, default=MANIFEST)
    c = commands.add_parser("check")
    c.add_argument("--dir", type=Path)
    c.add_argument("--manifest", type=Path, default=MANIFEST)
    s = commands.add_parser("summarize")
    s.add_argument("--dir", type=Path)
    s.add_argument("--results", type=Path, required=True)
    s.add_argument("--browser", required=True)
    s.add_argument("--version", required=True)
    s.add_argument("--manifest", type=Path, default=MANIFEST)
    s.add_argument("--out", type=Path)
    args = parser.parse_args(argv)
    try:
        if args.command == "build":
            sources = []
            for spec in args.source:
                name, kind, path = (spec.split(":", 2) + ["", ""])[:3]
                if not name or not path:
                    parser.error("--source takes NAME:KIND:FILE")
                sources.append((name, kind, Path(path)))
            entries = build(sources, args.out, set(args.server_feed), args.date)
            write_manifest(args.manifest, entries)
            for entry in entries:
                print(f"{entry['name']}: {entry['size']} addresses, sha256 {entry['sha256']}"
                      + ("" if entry["kind"] == "clean" else
                         f", independent: {entry['independent']} "
                         f"({entry['held_out']} held out)"))
            return 0
        manifest = load_manifest(args.manifest)
        if args.command == "check":
            problems = check(manifest, args.dir)
            for problem in problems:
                print(f"testsets.py check: {problem}", file=sys.stderr)
            if not problems:
                print(f"testsets.py check: {len(manifest.get('sets', []))} sets match the "
                      "manifest")
            return 1 if problems else 0
        fragment = summarize(manifest, args.dir, read_results(args.results),
                             args.browser, args.version)
        text = json.dumps(fragment, indent=2)
        if args.out:
            args.out.write_text(text + "\n", encoding="utf-8")
        print(text)
        return 0
    except SetError as error:
        print(f"testsets.py: {error}", file=sys.stderr)
        return 1
    except OSError as error:
        print(f"testsets.py: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
