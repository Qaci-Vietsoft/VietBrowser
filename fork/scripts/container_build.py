#!/usr/bin/env python3
"""Run autoninja inside the build container and record a report (build.py --detach).

Started by `build.py --detach` as the command of a detached container, so the
build, its log and its report survive the end of the session that started it.
Writes, under /chromium/logs (that is, $VB_CHROMIUM_ROOT/logs on the host):
  <name>.log     the build output
  <name>.json    the report: exit code, start and end times, wall time, the
                 container's peak memory (cgroup memory.peak) and output size
A report with "exit_code": null means the build is still running or was killed.
"""

from __future__ import annotations

import argparse
import datetime
import json
import subprocess
import sys
import time
from pathlib import Path


def now() -> str:
    return datetime.datetime.now().astimezone().isoformat(timespec="seconds")


def peak_memory_bytes() -> int | None:
    try:
        return int(Path("/sys/fs/cgroup/memory.peak").read_text().split()[0])
    except (OSError, ValueError, IndexError):
        return None


def dir_size_bytes(path: Path) -> int | None:
    result = subprocess.run(["du", "-sb", str(path)], capture_output=True, text=True)
    return int(result.stdout.split()[0]) if result.returncode == 0 and result.stdout else None


def write_report(path: Path, report: dict) -> None:
    tmp = path.with_suffix(".json.tmp")
    tmp.write_text(json.dumps(report, indent=2) + "\n")
    tmp.replace(path)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--name", required=True)
    parser.add_argument("--out", required=True, help="output directory, e.g. out/linux-dev")
    parser.add_argument("--jobs", type=int)
    parser.add_argument("targets", nargs="+")
    args = parser.parse_args(argv)

    logs = Path("/chromium/logs")
    logs.mkdir(exist_ok=True)
    log_path, report_path = logs / f"{args.name}.log", logs / f"{args.name}.json"
    command = ["autoninja", "-C", args.out] + (["-j", str(args.jobs)] if args.jobs else []) + args.targets
    report = {"name": args.name, "command": command, "started": now(), "finished": None,
              "exit_code": None}
    write_report(report_path, report)

    started = time.time()
    with log_path.open("w") as log:
        code = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT).returncode
    peak = peak_memory_bytes()
    size = dir_size_bytes(Path(args.out))
    report.update({
        "finished": now(),
        "exit_code": code,
        "wall_time_min": round((time.time() - started) / 60, 1),
        "peak_container_memory_gb": round(peak / 1e9, 1) if peak else None,
        "out_dir_gb": round(size / 1e9, 1) if size else None,
    })
    write_report(report_path, report)
    return code


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
