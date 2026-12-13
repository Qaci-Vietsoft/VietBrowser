#!/usr/bin/env python3
"""Run commands in the VietBrowser Chromium build container (design D7, task 1.1).

The Chromium checkout lives outside this repository, in the directory named by
$VB_CHROMIUM_ROOT. It is mounted at /chromium in the container; the container's
HOME is /chromium/.home, so depot_tools and vpython caches persist between runs.
This repository is mounted read-only at its own host path, so symlinks from the
checkout into fork/src resolve inside the container.

Usage:
  build_env.py image                      Build the image (if its tag is missing).
  build_env.py image --rebuild            Build it again from scratch.
  build_env.py run [options] -- CMD ...   Run CMD in the container.
  build_env.py info                       Print the settings that would be used.

Run options:
  --workdir DIR     Working directory inside /chromium (default: src if it
                    exists, else the checkout root).
  --network MODE    Docker network mode (default: bridge; "none" for tests
                    that must not reach the network).
  --env KEY=VALUE   Extra environment variable; may be repeated.
  --browser-sandbox Lift Docker's own seccomp filter so Chrome can set up its
                    sandbox (user namespaces) inside the container. Chrome's
                    seccomp-bpf sandbox still applies to its child processes.
  --cap-add CAP     Add a Linux capability, e.g. NET_RAW and NET_ADMIN for the
                    traffic test's capture; may be repeated.
  --fuse            Give the container FUSE (/dev/fuse, CAP_SYS_ADMIN, no
                    AppArmor profile), for ciopfs, the case-insensitive folder
                    of the Windows SDK in Windows cross builds.
  --min-free-gb N   Refuse to start if the checkout's disk has less than N GB
                    free (default: 60, the floor set in task 1.2).
  --name NAME       Container name, e.g. to sample `docker stats` during a build.
  --detach          Start the container in the background and return at once.
                    Docker runs it, so it survives the end of the session or
                    terminal that started it.

The image tag is derived from the Dockerfile's contents and the host UID/GID,
so editing the Dockerfile produces a new image instead of reusing a stale one.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DOCKER_DIR = REPO / "tools" / "chromium-build"
DOCKERFILE = DOCKER_DIR / "Dockerfile"
IMAGE_NAME = "vietbrowser-chromium-build"
MOUNT = "/chromium"
DEFAULT_MIN_FREE_GB = 60


class EnvError(Exception):
    pass


def image_tag() -> str:
    digest = hashlib.sha256()
    digest.update(DOCKERFILE.read_bytes())
    digest.update(f"{os.getuid()}:{os.getgid()}".encode())
    return f"{IMAGE_NAME}:{digest.hexdigest()[:12]}"


def chromium_root() -> Path:
    value = os.environ.get("VB_CHROMIUM_ROOT")
    if not value:
        raise EnvError(
            "VB_CHROMIUM_ROOT is not set. Point it at a directory outside this "
            "repository with well over 100 GB free, for example ~/vb-chromium."
        )
    root = Path(value).expanduser()
    if not root.is_absolute():
        raise EnvError(f"VB_CHROMIUM_ROOT must be an absolute path, got {value!r}")
    root = root.resolve()
    if root == REPO or REPO in root.parents:
        raise EnvError(
            f"VB_CHROMIUM_ROOT ({root}) is inside the repository ({REPO}). "
            "Chromium's source must stay out of this repository (design D2)."
        )
    return root


def check_free_disk(root: Path, min_free_gb: float) -> None:
    probe = root
    while not probe.exists():
        probe = probe.parent
    free_gb = shutil.disk_usage(probe).free / 1e9
    if free_gb < min_free_gb:
        raise EnvError(
            f"Only {free_gb:.0f} GB free on the disk holding {root}; at least "
            f"{min_free_gb:.0f} GB must stay free. Free disk (old out/ "
            "directories, caches) rather than other projects' Docker resources."
        )


def image_exists(tag: str) -> bool:
    result = subprocess.run(
        ["docker", "image", "inspect", tag],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    return result.returncode == 0


def build_image(rebuild: bool = False) -> str:
    tag = image_tag()
    if image_exists(tag) and not rebuild:
        print(f"Image {tag} is present.", file=sys.stderr)
        return tag
    cmd = [
        "docker", "build",
        "--tag", tag,
        "--build-arg", f"BUILDER_UID={os.getuid()}",
        "--build-arg", f"BUILDER_GID={os.getgid()}",
        "--file", str(DOCKERFILE),
    ]
    if rebuild:
        cmd.append("--no-cache")
    cmd.append(str(DOCKER_DIR))
    print("+ " + " ".join(cmd), file=sys.stderr)
    subprocess.run(cmd, check=True)
    return tag


def run_command(args: argparse.Namespace) -> int:
    if not args.command:
        raise EnvError("No command given. Example: build_env.py run -- gn --version")
    root = chromium_root()
    check_free_disk(root, args.min_free_gb)
    root.mkdir(parents=True, exist_ok=True)
    (root / ".home").mkdir(exist_ok=True)
    tag = build_image()

    if args.workdir:
        workdir = f"{MOUNT}/{args.workdir.strip('/')}"
    elif (root / "src").is_dir():
        workdir = f"{MOUNT}/src"
    else:
        workdir = MOUNT

    cmd = [
        "docker", "run", "--rm", "--init",
        "--label", "vietbrowser.build=1",
        "--network", args.network,
        "--shm-size", "2g",
        "--volume", f"{root}:{MOUNT}",
        "--volume", f"{REPO}:{REPO}:ro",
        "--env", f"HOME={MOUNT}/.home",
        "--env", f"VB_REPO={REPO}",
        "--workdir", workdir,
    ]
    if args.name:
        cmd += ["--name", args.name]
    if args.detach:
        cmd.append("--detach")
    else:
        if sys.stdin.isatty():
            cmd.append("--interactive")
        if sys.stdout.isatty():
            cmd.append("--tty")
    for item in args.env:
        if "=" not in item:
            raise EnvError(f"--env expects KEY=VALUE, got {item!r}")
        cmd += ["--env", item]
    if args.browser_sandbox:
        cmd += ["--security-opt", "seccomp=unconfined"]
    for cap in args.cap_add:
        cmd += ["--cap-add", cap]
    if args.fuse:
        cmd += ["--device", "/dev/fuse", "--cap-add", "SYS_ADMIN",
                "--security-opt", "apparmor=unconfined"]
    cmd.append(tag)
    cmd += args.command
    return subprocess.run(cmd).returncode


def print_info() -> None:
    print(f"repository     {REPO}")
    print(f"dockerfile     {DOCKERFILE}")
    print(f"image tag      {image_tag()} ({'present' if image_exists(image_tag()) else 'not built'})")
    try:
        root = chromium_root()
        probe = root if root.exists() else root.parent
        free_gb = shutil.disk_usage(probe).free / 1e9
        print(f"chromium root  {root} (mounted at {MOUNT}; {free_gb:.0f} GB free)")
    except EnvError as error:
        print(f"chromium root  not usable: {error}")


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    sub = parser.add_subparsers(dest="action", required=True)

    image = sub.add_parser("image", help="build the image")
    image.add_argument("--rebuild", action="store_true", help="build without the cache")

    run = sub.add_parser("run", help="run a command in the container")
    run.add_argument("--workdir", help="directory inside /chromium")
    run.add_argument("--network", default="bridge", help="docker network mode")
    run.add_argument("--env", action="append", default=[], help="KEY=VALUE")
    run.add_argument("--browser-sandbox", action="store_true",
                     help="lift Docker's seccomp filter so Chrome's sandbox can start")
    run.add_argument("--cap-add", action="append", default=[], metavar="CAP",
                     help="add a Linux capability (repeatable)")
    run.add_argument("--fuse", action="store_true",
                     help="FUSE for ciopfs (Windows cross builds)")
    run.add_argument("--min-free-gb", type=float, default=DEFAULT_MIN_FREE_GB)
    run.add_argument("--name", help="container name (for docker stats while it runs)")
    run.add_argument("--detach", action="store_true",
                     help="start the container in the background and return; it keeps "
                          "running after this session ends")
    run.add_argument("command", nargs=argparse.REMAINDER)

    sub.add_parser("info", help="print the settings that would be used")

    args = parser.parse_args(argv)
    if args.action == "run" and args.command[:1] == ["--"]:
        args.command = args.command[1:]
    return args


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    try:
        if args.action == "image":
            build_image(rebuild=args.rebuild)
            return 0
        if args.action == "run":
            return run_command(args)
        print_info()
        return 0
    except EnvError as error:
        print(f"build_env.py: {error}", file=sys.stderr)
        return 2
    except subprocess.CalledProcessError as error:
        print(f"build_env.py: command failed with exit code {error.returncode}", file=sys.stderr)
        return error.returncode or 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
