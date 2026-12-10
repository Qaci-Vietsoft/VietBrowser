#!/usr/bin/env python3
"""Check the requirements carry-over matrix against the paused foundation specs.

Task 6.1 of the OpenSpec change `establish-chromium-fork` (design D9).

The script reads every `### Requirement:` header from the 13 paused spec files
in `<wb_old>/openspec/changes/establish-vietbrowser-foundation/specs/`. It then
parses the matrix rows of `docs/product/requirements-carry-over.md` and checks
that:
  - every paused requirement appears exactly once, in its own capability section;
  - every row names a paused requirement;
  - every row has a valid classification (met by Chromium, customize, drop),
    a reason, and a Chromium reference ("-" or an em dash is allowed only for
    drop rows);
  - every customize row names a follow-up;
  - the summary table matches the counts computed from the rows.

It exits with status 0 and prints counts per capability on success, with
status 1 and a list of problems on failure, and with status 2 if an input
file is missing.

Python 3.10, standard library only.
"""

from __future__ import annotations

import argparse
import re
import sys
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path

# The 13 paused capabilities, in the order used by the matrix document.
CAPABILITIES = (
    "trust-boundaries",
    "engine-host",
    "browser-shell",
    "tab-management",
    "navigation",
    "omnibox",
    "browsing-history",
    "browser-settings",
    "connection-security",
    "safe-browsing",
    "site-permissions",
    "localization",
    "accessibility",
)

CLASSIFICATIONS = ("met by Chromium", "customize", "drop")
EMPTY_MARKERS = {"", "-", "—", "–"}  # empty, hyphen, em dash, en dash

SPECS_SUBDIR = Path("openspec/changes/establish-vietbrowser-foundation/specs")
REQUIREMENT_PREFIX = "### Requirement:"
MATRIX_COLUMNS = ("Requirement", "Classification", "Reason", "Chromium reference", "Follow-up")
SUMMARY_COLUMNS = ("Capability", "Requirements", "Met by Chromium", "Customize", "Drop")

HEADING_RE = re.compile(r"^(#{1,6})\s+(.*?)\s*$")
CELL_SPLIT_RE = re.compile(r"(?<!\\)\|")
SEPARATOR_CELL_RE = re.compile(r"^:?-{3,}:?$")


@dataclass
class Row:
    capability: str  # section the row appears in
    line: int
    cells: list[str]

    @property
    def requirement(self) -> str:
        return self.cells[0]


def split_cells(line: str) -> list[str]:
    """Split a Markdown table row into stripped cells (escaped pipes are kept)."""
    body = line.strip()
    if body.startswith("|"):
        body = body[1:]
    if body.endswith("|") and not body.endswith("\\|"):
        body = body[:-1]
    return [cell.strip().replace("\\|", "|") for cell in CELL_SPLIT_RE.split(body)]


def is_separator(cells: list[str]) -> bool:
    return all(SEPARATOR_CELL_RE.match(cell) for cell in cells)


def section_capability(heading_text: str) -> str | None:
    """Return the capability named by a level-2 heading such as '## 3. browser-shell'."""
    text = re.sub(r"^\d+\.\s*", "", heading_text).strip().strip("`").strip()
    return text if text in CAPABILITIES else None


def read_paused_requirements(specs_dir: Path, problems: list[str]) -> dict[str, list[str]]:
    """Map each capability to its requirement headers, in file order."""
    requirements: dict[str, list[str]] = {}
    for capability in CAPABILITIES:
        spec = specs_dir / capability / "spec.md"
        if not spec.is_file():
            raise FileNotFoundError(f"paused spec not found: {spec}")
        headers = []
        for line in spec.read_text(encoding="utf-8").splitlines():
            if line.startswith(REQUIREMENT_PREFIX):
                headers.append(line[len(REQUIREMENT_PREFIX):].strip())
        if not headers:
            problems.append(f"{spec}: no '{REQUIREMENT_PREFIX}' headers found")
        for header, count in Counter(headers).items():
            if count > 1:
                problems.append(
                    f"{spec}: requirement header appears {count} times in the paused spec: {header!r}"
                )
        requirements[capability] = headers
    return requirements


def parse_matrix(matrix: Path, problems: list[str]) -> tuple[list[Row], set[str], dict[str, list[int]]]:
    """Parse capability-section rows and the summary table of the matrix document.

    Returns the matrix rows, the capability sections found, and the summary
    table as {capability or 'Total': [requirements, met, customize, drop]}.
    """
    rows: list[Row] = []
    sections_found: set[str] = set()
    summary: dict[str, list[int]] = {}
    current_capability: str | None = None
    current_heading = ""
    in_summary_table = False

    for number, line in enumerate(matrix.read_text(encoding="utf-8").splitlines(), start=1):
        heading = HEADING_RE.match(line)
        if heading:
            level, text = len(heading.group(1)), heading.group(2)
            if level <= 2:
                current_heading = text
                current_capability = section_capability(text) if level == 2 else None
                if current_capability:
                    if current_capability in sections_found:
                        problems.append(
                            f"line {number}: second section for capability '{current_capability}'"
                        )
                    sections_found.add(current_capability)
            in_summary_table = False
            continue

        if not line.lstrip().startswith("|"):
            in_summary_table = False
            continue

        cells = split_cells(line)
        if is_separator(cells):
            continue

        # Summary table: header row starts with "Capability".
        if cells and cells[0] == SUMMARY_COLUMNS[0]:
            in_summary_table = True
            if tuple(cells) != SUMMARY_COLUMNS:
                problems.append(
                    f"line {number}: summary table columns are {cells}, expected {list(SUMMARY_COLUMNS)}"
                )
            continue
        if in_summary_table:
            name = cells[0]
            if name != "Total" and name not in CAPABILITIES:
                problems.append(f"line {number}: summary table names an unknown capability {name!r}")
                continue
            try:
                summary[name] = [int(cell) for cell in cells[1:5]]
            except ValueError:
                problems.append(f"line {number}: summary row for {name!r} has non-numeric counts")
            if len(cells) != len(SUMMARY_COLUMNS):
                problems.append(f"line {number}: summary row for {name!r} has {len(cells)} cells")
            continue

        if current_capability is None:
            continue  # tables outside capability sections are not matrix rows

        if cells and cells[0] == MATRIX_COLUMNS[0]:
            if tuple(cells) != MATRIX_COLUMNS:
                problems.append(
                    f"line {number}: matrix columns in section '{current_heading}' are {cells}, "
                    f"expected {list(MATRIX_COLUMNS)}"
                )
            continue

        if len(cells) != len(MATRIX_COLUMNS):
            problems.append(
                f"line {number}: matrix row has {len(cells)} cells, expected {len(MATRIX_COLUMNS)}: "
                f"{cells[0]!r}"
            )
            continue
        rows.append(Row(capability=current_capability, line=number, cells=cells))

    return rows, sections_found, summary


def check(requirements: dict[str, list[str]], rows: list[Row], sections_found: set[str],
          summary: dict[str, list[int]], problems: list[str]) -> dict[str, Counter]:
    """Run all matrix checks; return classification counts per capability."""
    owner_of: dict[str, list[str]] = defaultdict(list)
    for capability, headers in requirements.items():
        for header in headers:
            owner_of[header].append(capability)

    for capability in CAPABILITIES:
        if capability not in sections_found:
            problems.append(f"no section for capability '{capability}' in the matrix")

    rows_by_text: dict[str, list[Row]] = defaultdict(list)
    for row in rows:
        rows_by_text[row.requirement].append(row)

    # Every paused requirement exactly once, in its own capability section.
    for capability, headers in requirements.items():
        for header in headers:
            found = rows_by_text.get(header, [])
            if not found:
                problems.append(f"missing: {capability} / {header!r}")
                continue
            if len(found) > 1:
                lines = ", ".join(str(r.line) for r in found)
                problems.append(f"listed {len(found)} times (lines {lines}): {capability} / {header!r}")
            for row in found:
                if row.capability not in owner_of[header]:
                    problems.append(
                        f"line {row.line}: {header!r} is a {capability} requirement but is listed "
                        f"under '{row.capability}'"
                    )

    counts: dict[str, Counter] = {capability: Counter() for capability in CAPABILITIES}
    for row in rows:
        requirement, classification, reason, reference, follow_up = row.cells
        where = f"line {row.line} ({row.capability} / {requirement!r})"
        if requirement not in owner_of:
            problems.append(f"{where}: not a requirement header of any paused spec")
        if classification not in CLASSIFICATIONS:
            problems.append(
                f"{where}: classification {classification!r} is not one of {list(CLASSIFICATIONS)}"
            )
        else:
            counts[row.capability][classification] += 1
        if reason in EMPTY_MARKERS:
            problems.append(f"{where}: no reason given")
        if reference in EMPTY_MARKERS and (reference == "" or classification != "drop"):
            problems.append(f"{where}: no Chromium reference (only drop rows may use '—')")
        if classification == "customize" and follow_up in EMPTY_MARKERS:
            problems.append(f"{where}: customize row names no follow-up change")

    # Summary table must match the rows.
    if not summary:
        problems.append("summary table (header 'Capability | Requirements | ...') not found")
    else:
        totals = [0, 0, 0, 0]
        for capability in CAPABILITIES:
            c = counts[capability]
            computed = [sum(c.values()), c["met by Chromium"], c["customize"], c["drop"]]
            totals = [a + b for a, b in zip(totals, computed)]
            stated = summary.get(capability)
            if stated is None:
                problems.append(f"summary table has no row for '{capability}'")
            elif stated != computed:
                problems.append(
                    f"summary row for '{capability}' says {stated}, rows give {computed} "
                    f"(requirements, met, customize, drop)"
                )
            expected_total = len(requirements[capability])
            if stated is not None and stated[0] != expected_total:
                problems.append(
                    f"summary row for '{capability}' says {stated[0]} requirements, "
                    f"the paused spec has {expected_total}"
                )
        stated_total = summary.get("Total")
        if stated_total is None:
            problems.append("summary table has no 'Total' row")
        elif stated_total != totals:
            problems.append(f"summary 'Total' row says {stated_total}, rows give {totals}")

    return counts


def main(argv: list[str] | None = None) -> int:
    repo_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument(
        "--wb-old",
        type=Path,
        default=repo_root.parent / "wb_old",
        help="path to the paused Tauri repository (default: ../wb_old relative to the repo root)",
    )
    parser.add_argument(
        "--matrix",
        type=Path,
        default=repo_root / "docs/product/requirements-carry-over.md",
        help="path to the carry-over matrix (default: docs/product/requirements-carry-over.md)",
    )
    args = parser.parse_args(argv)

    specs_dir = args.wb_old / SPECS_SUBDIR
    problems: list[str] = []
    try:
        if not specs_dir.is_dir():
            raise FileNotFoundError(f"paused specs directory not found: {specs_dir}")
        if not args.matrix.is_file():
            raise FileNotFoundError(f"matrix document not found: {args.matrix}")
        requirements = read_paused_requirements(specs_dir, problems)
        rows, sections_found, summary = parse_matrix(args.matrix, problems)
    except FileNotFoundError as error:
        print(f"error: {error}", file=sys.stderr)
        return 2

    counts = check(requirements, rows, sections_found, summary, problems)

    if problems:
        print(f"Carry-over matrix check FAILED: {len(problems)} problem(s)")
        for problem in problems:
            print(f"  - {problem}")
        return 1

    total_requirements = sum(len(h) for h in requirements.values())
    print(
        f"Carry-over matrix OK: {total_requirements} requirements from {len(CAPABILITIES)} paused "
        f"specs, each listed exactly once under its capability."
    )
    print(f"  {'capability':<22}{'reqs':>5}{'met':>6}{'customize':>11}{'drop':>6}")
    totals = Counter()
    for capability in CAPABILITIES:
        c = counts[capability]
        totals.update(c)
        print(
            f"  {capability:<22}{sum(c.values()):>5}{c['met by Chromium']:>6}"
            f"{c['customize']:>11}{c['drop']:>6}"
        )
    print(
        f"  {'total':<22}{sum(totals.values()):>5}{totals['met by Chromium']:>6}"
        f"{totals['customize']:>11}{totals['drop']:>6}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
