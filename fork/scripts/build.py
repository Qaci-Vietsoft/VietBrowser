#!/usr/bin/env python3
"""Build a Chromium target in the build container (tasks 1.3 and 2.1, design D7).

  build.py linux-dev                 build `chrome` for the linux-dev target
  build.py linux-dev chrome chromedriver

Writes $VB_CHROMIUM_ROOT/src/out/<target>/args.gn from fork/config/<target>.gn
(only when it changed), runs `gn gen` and `autoninja` in the container, and
reports wall time, the container's peak memory (sampled with `docker stats`)
and the output directory's size as one JSON line on stdout.

Options:
  --jobs N        pass -j N to autoninja (default: autoninja's choice)
  --gen-only      run gn gen only
  --gn-arg K=V    add a GN argument for this build only, after the config's
                  (repeatable). Used for test builds in the same output folder,
                  e.g. --gn-arg vietbrowser_contradicting_feature_override_for_testing=true
                  (add-scam-and-login-protection task 2.3). The next build
                  without it restores the config's arguments.
  --detach        start the build in a detached container and return at once.
                  The build keeps running after this session or terminal ends.
                  Its log and JSON report (wall time, peak memory from the
                  container's cgroup, output size) are written by
                  fork/scripts/container_build.py to $VB_CHROMIUM_ROOT/logs/.

  build.py status   show detached builds: running or finished, last progress
                    line, and the report once the build has ended

Windows targets (a config with target_os = "win", e.g. win-dev) are cross
builds (establish-chromium-fork task 7.1, docs/win_cross.md). They need the
packaged Visual Studio and Windows SDK toolchain in
$VB_CHROMIUM_ROOT/win-toolchain, with an `env` file of KEY=VALUE lines
(DEPOT_TOOLS_WIN_TOOLCHAIN_BASE_URL and GYP_MSVS_HASH_<hash>), passed to the
container. The container gets FUSE, and the SDK's case-insensitive folder
(ciopfs) is mounted before gn and ninja run.
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_env  # noqa: E402

CONFIG_DIR = build_env.REPO / "fork" / "config"

# Chromium's build/vs_toolchain.py mounts the case-insensitive SDK folder only
# when it downloads the toolchain; each new container must mount it again.
# ciopfs keeps a file open for every header a compiler has open, so it gets
# the hard limit of open files: with the default soft limit (1024), a parallel
# build stopped with "Too many open files" (2026-12-13).
MOUNT_WINDOWS_SDK = (
    'ulimit -n "$(ulimit -Hn)"; '
    'd=third_party/depot_tools/win_toolchain; '
    'mountpoint -q "$d/vs_files" || build/ciopfs -o use_ino "$d/vs_files.ciopfs" "$d/vs_files" '
    '|| { echo "build.py: cannot mount the Windows SDK folder (ciopfs)" >&2; exit 1; }; '
    'exec "$@"')


def is_windows_config(text: str) -> bool:
    return re.search(r'^\s*target_os\s*=\s*"win"', text, re.MULTILINE) is not None


def windows_options(root: Path) -> tuple[list[str], list[str]]:
    """The container options and the command prefix of a Windows cross build."""
    env_file = root / "win-toolchain" / "env"
    if not env_file.is_file():
        raise build_env.EnvError(
            f"no {env_file}: package the Visual Studio toolchain first "
            "(docs/win_cross.md; fork/scripts/winvm.py)")
    options = ["--fuse"]
    for line in env_file.read_text().splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            if "=" not in line:
                raise build_env.EnvError(f"{env_file}: expected KEY=VALUE, got {line!r}")
            options += ["--env", line]
    return options, ["bash", "-c", MOUNT_WINDOWS_SDK, "build.py"]


UNITS = {"B": 1, "KiB": 2**10, "MiB": 2**20, "GiB": 2**30, "TiB": 2**40,
         "kB": 1e3, "MB": 1e6, "GB": 1e9}


def parse_mem(text: str) -> float:
    match = re.match(r"\s*([\d.]+)\s*([A-Za-z]+)", text)
    if not match:
        return 0.0
    return float(match.group(1)) * UNITS.get(match.group(2), 1)


class MemorySampler(threading.Thread):
    def __init__(self, name: str, interval: float = 10.0):
        super().__init__(daemon=True)
        self.name_ = name
        self.interval = interval
        self.peak = 0.0
        self.stop = threading.Event()

    def run(self) -> None:
        while not self.stop.is_set():
            out = subprocess.run(
                ["docker", "stats", "--no-stream", "--format", "{{.MemUsage}}", self.name_],
                capture_output=True, text=True,
            ).stdout
            if out.strip():
                self.peak = max(self.peak, parse_mem(out.split("/")[0]))
            self.stop.wait(self.interval)


def dir_size_gb(path: Path) -> float:
    if not path.exists():
        return 0.0
    out = subprocess.run(["du", "-sb", str(path)], capture_output=True, text=True).stdout
    return int(out.split()[0]) / 1e9 if out else 0.0


def run_in_container(command: list[str], name: str | None = None,
                     options: list[str] | None = None) -> int:
    argv = ["run"] + (["--name", name] if name else []) + (options or []) + ["--", *command]
    return build_env.run_command(build_env.parse_args(argv))


PROGRESS = re.compile(r"^\[(\d+)/(\d+)\]")


def last_progress_line(log: Path) -> str:
    if not log.exists():
        return "(no log yet)"
    with log.open("rb") as fh:
        fh.seek(max(0, log.stat().st_size - 16384))
        tail = fh.read().decode("utf-8", "replace")
    lines = [l for l in re.split(r"[\r\n]+", tail) if l.strip()]
    progress = [l for l in lines if PROGRESS.match(l)]
    return (progress or lines or ["(empty log)"])[-1][:160]


def container_state(name: str) -> str:
    out = subprocess.run(["docker", "ps", "--all", "--filter", f"name=^{name}$",
                          "--format", "{{.Status}}"], capture_output=True, text=True).stdout.strip()
    return out or "no container (finished and removed, or never started)"


def status() -> int:
    try:
        root = build_env.chromium_root()
    except build_env.EnvError as error:
        print(f"build.py: {error}", file=sys.stderr)
        return 2
    reports = sorted((root / "logs").glob("*.json"), key=lambda p: p.stat().st_mtime)
    if not reports:
        print("No detached builds recorded in", root / "logs")
        return 0
    for path in reports[-5:]:
        report = json.loads(path.read_text())
        name = report.get("name", path.stem)
        print(f"{name}")
        if report.get("note"):
            print(f"  note       {report['note']}")
        if report.get("started"):
            print(f"  started    {report['started']}")
            print(f"  container  {container_state(name)}")
            print(f"  progress   {last_progress_line(path.with_suffix('.log'))}")
        if report.get("exit_code") is not None:
            print(f"  finished   {report['finished']}  exit code {report['exit_code']}  "
                  f"wall {report.get('wall_time_min')} min  peak memory "
                  f"{report.get('peak_container_memory_gb')} GB  out {report.get('out_dir_gb')} GB")
        if path.with_suffix(".log").exists():
            print(f"  log        {path.with_suffix('.log')}")
    return 0


def main(argv: list[str]) -> int:
    if argv[:1] == ["status"]:
        return status()
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("target", help="config name in fork/config, e.g. linux-dev")
    parser.add_argument("ninja_targets", nargs="*", default=["chrome"])
    parser.add_argument("--jobs", type=int)
    parser.add_argument("--gen-only", action="store_true")
    parser.add_argument("--detach", action="store_true")
    parser.add_argument("--gn-arg", action="append", default=[], metavar="KEY=VALUE")
    args = parser.parse_args(argv)
    for item in args.gn_arg:
        if not re.fullmatch(r"[a-z_][a-z0-9_]*=\S.*", item):
            print(f"build.py: --gn-arg expects KEY=VALUE, got {item!r}", file=sys.stderr)
            return 2

    config = CONFIG_DIR / f"{args.target}.gn"
    if not config.exists():
        print(f"build.py: no config {config}", file=sys.stderr)
        return 2
    try:
        root = build_env.chromium_root()
    except build_env.EnvError as error:
        print(f"build.py: {error}", file=sys.stderr)
        return 2
    src = root / "src"
    if not (src / "chrome" / "VERSION").exists():
        print(f"build.py: no Chromium checkout in {src}; run fork/scripts/sync.py", file=sys.stderr)
        return 2

    out_rel = f"out/{args.target}"
    out_dir = src / out_rel
    out_dir.mkdir(parents=True, exist_ok=True)
    args_gn = out_dir / "args.gn"
    wanted = f"# Generated by fork/scripts/build.py from fork/config/{args.target}.gn\n" + config.read_text()
    if args.gn_arg:
        wanted += "\n# For this build only (build.py --gn-arg):\n" + "".join(
            f"{item.split('=', 1)[0].strip()} = {item.split('=', 1)[1].strip()}\n"
            for item in args.gn_arg)
    if not args_gn.exists() or args_gn.read_text() != wanted:
        args_gn.write_text(wanted)

    options: list[str] = []
    prefix: list[str] = []
    if is_windows_config(config.read_text()):
        try:
            options, prefix = windows_options(root)
        except build_env.EnvError as error:
            print(f"build.py: {error}", file=sys.stderr)
            return 2

    started = time.time()
    code = run_in_container(prefix + ["gn", "gen", out_rel], options=options)
    if code != 0 or args.gen_only:
        return code

    name = f"vb-build-{args.target}-{int(started)}"
    if args.detach:
        runner = str(build_env.REPO / "fork" / "scripts" / "container_build.py")
        command = ["python3", runner, "--name", name, "--out", out_rel]
        command += (["--jobs", str(args.jobs)] if args.jobs else []) + args.ninja_targets
        argv_run = ["run", "--detach", "--name", name, *options, "--", *prefix, *command]
        code = build_env.run_command(build_env.parse_args(argv_run))
        if code == 0:
            print(f"Started {name} in the background. It keeps running after this session ends.")
            print(f"  progress: fork/scripts/build.py status")
            print(f"  log:      {root / 'logs' / (name + '.log')}")
            print(f"  report:   {root / 'logs' / (name + '.json')}")
        return code

    sampler = MemorySampler(name)
    sampler.start()
    ninja = ["autoninja", "-C", out_rel] + (["-j", str(args.jobs)] if args.jobs else []) + args.ninja_targets
    code = run_in_container(prefix + ninja, name=name, options=options)
    sampler.stop.set()
    sampler.join(timeout=30)

    report = {
        "target": args.target,
        "ninja_targets": args.ninja_targets,
        "exit_code": code,
        "wall_time_min": round((time.time() - started) / 60, 1),
        "peak_container_memory_gb": round(sampler.peak / 1e9, 1),
        "out_dir_gb": round(dir_size_gb(out_dir), 1),
    }
    print(json.dumps(report), flush=True)
    return code


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
