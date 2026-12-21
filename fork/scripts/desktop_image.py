#!/usr/bin/env python3
"""Desktop image: the Linux development build in a Docker image with noVNC.

For trying VietBrowser on a machine without a Linux desktop, for example a
Mac with Docker Desktop: the browser runs in a small Debian desktop inside the
container, and is shown in any web browser at http://localhost:6080/vietbrowser.html.
The image files are in tools/vietbrowser-desktop/.

This is a development build. It must not be published as a release
(platform-support spec): push it only to a private repository.

Commands:
  build   Stage the browser files of out/<target> (binaries stripped, the
          same file list as Chromium's Linux installer), write the release
          record, and build the image vietbrowser-desktop:<version>-<commit>.
  smoke   Start the image; check that the entry page answers (no-cache),
          that the viewer loads in a clean browser and connects, that the
          VNC server answers over the WebSocket, that the browser got
          past the first-run dialogs (its profile exists) and that its
          renderers run in the seccomp sandbox; check that the program is
          /opt/vietbrowser/vietbrowser, that no file in /opt/vietbrowser is
          named chrome, and that the browser's processes are named
          vietbrowser (ps -o comm=); save a screenshot; stop it.
  profile Whether a profile kept in a volume carries over from one image to
          another (--old IMAGE --new IMAGE, with each image's program): a
          container of the old image adds a bookmark to a new volume, a
          container of the new image looks for it, and the volume is
          removed. Runs profile_carryover_check.py in each container, headless,
          on the image's profile folder.
  push    Tag the image as REPOSITORY:<tag> and push it. Only to a private
          repository; the command asks for --private-confirmed.

Run: python3 fork/scripts/desktop_image.py build|smoke|profile|push [...]
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
VIEWER_CHECK = Path(__file__).resolve().parent / "desktop_viewer_check.py"
PROFILE_CHECK = Path(__file__).resolve().parent / "profile_carryover_check.py"
PROGRAM = "/opt/vietbrowser/vietbrowser"  # rebrand-addresses-and-program-name, design D6
ENTRY_PAGE = "vietbrowser.html"
IMAGE_FILES = ("Dockerfile", "start.sh", "novnc-server")  # from tools/vietbrowser-desktop
IMAGE_DIR = REPO / "tools" / "vietbrowser-desktop"
IMAGE_NAME = "vietbrowser-desktop"

# (file in out/<target>, required). The same files as Chromium's Linux
# installer (chrome/installer/linux/common/installer.py), without the setuid
# sandbox helper (the namespace sandbox is used) and the Qt shims (GTK is),
# plus VietBrowser's initial_preferences (//vietbrowser:initial_preferences),
# without which the first start stops at a blank terms-of-service dialog. The
# AI agent's connector (add-ai-agent, design D3) is run inside the container
# with `docker exec -i`.
FILES = [
    ("vietbrowser", True),
    ("initial_preferences", True),
    ("chrome_crashpad_handler", True),
    ("vietbrowser-agent-mcp", True),
    ("resources.pak", True),
    ("chrome_100_percent.pak", True),
    ("chrome_200_percent.pak", True),
    ("icudtl.dat", True),
    ("v8_context_snapshot.bin", False),
    ("snapshot_blob.bin", False),
    ("libEGL.so", True),
    ("libGLESv2.so", True),
    ("libvk_swiftshader.so", True),
    ("libvulkan.so.1", True),
    ("vk_swiftshader_icd.json", True),
    ("MEIPreload/manifest.json", False),
    ("MEIPreload/preloaded_data.pb", False),
    ("product_logo_48.png", False),
]
PROFILE_FOLDER = "/home/vietbrowser/.config/vietbrowser-dev"
PROFILE_PREFERENCES = f"{PROFILE_FOLDER}/Default/Preferences"
STRIP = {"vietbrowser", "chrome_crashpad_handler", "vietbrowser-agent-mcp",
         "libEGL.so", "libGLESv2.so", "libvk_swiftshader.so", "libvulkan.so.1"}


class ImageError(Exception):
    pass


def chromium_root() -> Path:
    return Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser()


def files_to_stage(out: Path) -> list[Path]:
    """Relative paths to copy from out/, locales included; fails on a missing one."""
    chosen, missing = [], []
    for name, required in FILES:
        if (out / name).is_file():
            chosen.append(Path(name))
        elif required:
            missing.append(name)
    locales = sorted(p.relative_to(out) for p in (out / "locales").glob("*.pak"))
    if not locales:
        missing.append("locales/*.pak")
    if missing:
        raise ImageError(f"not in {out}: {', '.join(missing)} (build chrome first)")
    return chosen + locales


def stage(out: Path, context: Path, version: str) -> int:
    """Copies the files into context/vietbrowser; returns the staged size in bytes."""
    if context.exists():
        shutil.rmtree(context)
    target = context / "vietbrowser"
    for rel in files_to_stage(out):
        dest = target / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(out / rel, dest)
        if rel.name in STRIP:
            subprocess.run(["strip", "--strip-unneeded", str(dest)], check=True)
    (target / "VERSION").write_text(version + "\n")
    for name in IMAGE_FILES:
        shutil.copy2(IMAGE_DIR / name, context / name)
    return sum(p.stat().st_size for p in target.rglob("*") if p.is_file())


def release_record(out: Path) -> dict:
    """Writes the release record for out/ (verify.py currency's record) and reads it."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import currency  # noqa: E402
    record = currency.make_record(out.name, out.parent.parent)
    (out / currency.RECORD_NAME).write_text(json.dumps(record, indent=2) + "\n")
    return record


def image_tag(record: dict) -> str:
    commit = record["vietbrowser_commit"]
    short = commit[:7] + ("-dirty" if commit.endswith("-dirty") else "")
    return f"{record['vietbrowser_version']}-dev-{short}"


def build(target: str) -> str:
    out = chromium_root() / "src" / "out" / target
    record = release_record(out)
    tag = image_tag(record)
    context = chromium_root() / "images" / "desktop-context"
    size = stage(out, context, f"{record['vietbrowser_version']} (Chromium "
                 f"{record['chromium_version']}, {record['vietbrowser_commit'][:12]})")
    print(f"staged {size / 1e6:.0f} MB from {out}")
    started = time.time()
    subprocess.run(["docker", "build", "--pull",
                    "--build-arg", f"VIETBROWSER_VERSION={record['vietbrowser_version']}",
                    "--build-arg", f"CHROMIUM_VERSION={record['chromium_version']}",
                    "--build-arg", f"VIETBROWSER_COMMIT={record['vietbrowser_commit']}",
                    "-t", f"{IMAGE_NAME}:{tag}", "-t", f"{IMAGE_NAME}:latest", str(context)],
                   check=True)
    print(f"built {IMAGE_NAME}:{tag} in {time.time() - started:.0f} s")
    return tag


def vnc_greeting(port: int) -> bytes:
    """Opens noVNC's WebSocket, as the web client does, and returns the VNC
    server's first message (b"RFB 003.008\\n" when the desktop is reachable)."""
    import base64
    import socket
    key = base64.b64encode(os.urandom(16)).decode()
    with socket.create_connection(("127.0.0.1", port), timeout=5) as sock:
        sock.sendall((f"GET /websockify HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\n"
                      "Upgrade: websocket\r\nConnection: Upgrade\r\n"
                      f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n"
                      "Sec-WebSocket-Protocol: binary\r\n\r\n").encode())
        data = b""
        while b"\r\n\r\n" not in data:
            chunk = sock.recv(4096)
            if not chunk:
                return b""
            data += chunk
        head, frame = data.split(b"\r\n\r\n", 1)
        if not head.startswith(b"HTTP/1.1 101"):
            return b""
        while len(frame) < 2 or len(frame) < 2 + (frame[1] & 0x7F):
            chunk = sock.recv(4096)
            if not chunk:
                break
            frame += chunk
        return frame[2:2 + (frame[1] & 0x7F)] if len(frame) >= 2 else b""


def smoke(image: str, shot: Path, port: int = 16080, timeout: float = 60) -> dict:
    """Starts the image, checks noVNC and the browser window, saves a screenshot.

    covers: program-file-name/program-file-on-linux#process-list
    covers: program-file-name/program-file-on-linux#desktop-image
    """
    name = f"vietbrowser-desktop-smoke-{os.getpid()}"
    subprocess.run(["docker", "run", "-d", "--rm", "--name", name, "--shm-size", "2g",
                    "--security-opt", "seccomp=unconfined", "-p", f"127.0.0.1:{port}:6080",
                    image], check=True, capture_output=True)
    result = {"image": image, "novnc": False, "no_cache": False, "browser_processes": 0,
              "sandbox": None, "profile_created": False, "viewer": {}}
    try:
        deadline = time.time() + timeout
        while time.time() < deadline and not result["novnc"]:
            try:
                with urllib.request.urlopen(f"http://127.0.0.1:{port}/{ENTRY_PAGE}", timeout=2) as r:
                    result["novnc"] = r.status == 200 and b"vnc.html?autoconnect" in r.read()
                    result["no_cache"] = r.headers.get("Cache-Control") == "no-cache"
            except OSError:
                time.sleep(1)
        while time.time() < deadline:
            ps = subprocess.run(["docker", "exec", name, "ps", "-eo", "args"],
                                capture_output=True, text=True).stdout
            result["browser_processes"] = sum(1 for line in ps.splitlines()
                                              if line.startswith(PROGRAM))
            if any("--type=renderer" in line for line in ps.splitlines()):
                break
            time.sleep(1)
        result["vnc_greeting"] = vnc_greeting(port).decode(errors="replace").strip()
        # The profile is created only after the first-run terms dialog, so a
        # profile means the browser did not stop there.
        while time.time() < deadline and not result["profile_created"]:
            result["profile_created"] = subprocess.run(
                ["docker", "exec", name, "test", "-f", PROFILE_PREFERENCES]).returncode == 0
            if not result["profile_created"]:
                time.sleep(1)
        time.sleep(5)  # let the first window paint
        log = subprocess.run(["docker", "exec", name, "cat", "/tmp/vietbrowser.log"],
                             capture_output=True, text=True).stdout
        # Seccomp mode 2 (filter) in every renderer: Chromium's sandbox is on.
        modes = subprocess.run(
            ["docker", "exec", name, "sh", "-c",
             "for p in $(pgrep -f -- '--type=[r]enderer'); do "
             "sed -n 's/^Seccomp:[[:space:]]*//p' /proc/$p/status; done"],
            capture_output=True, text=True).stdout.split()
        result["renderer_seccomp_modes"] = modes
        result["sandbox"] = bool(modes) and set(modes) == {"2"} and "No usable sandbox" not in log
        result["log_tail"] = log.splitlines()[-5:]
        # The program file and the processes' names (program-file-name).
        result["program"] = subprocess.run(["docker", "exec", name, "test", "-x", PROGRAM]
                                           ).returncode == 0
        result["files_named_chrome"] = subprocess.run(
            ["docker", "exec", name, "find", "/opt/vietbrowser", "-name", "chrome"],
            capture_output=True, text=True).stdout.split()
        names: dict[str, int] = {}
        all_names: set[str] = set()
        for line in subprocess.run(["docker", "exec", name, "ps", "-eo", "comm=,args="],
                                   capture_output=True, text=True).stdout.splitlines():
            comm, _, args = line.strip().partition(" ")
            all_names.add(comm)
            if args.strip().startswith(PROGRAM):
                names[comm] = names.get(comm, 0) + 1
        result["browser_process_names"] = names
        result["process_named_chrome"] = "chrome" in all_names
        raw = subprocess.run(["docker", "exec", name, "cat", "/tmp/fb/Xvfb_screen0"],
                             capture_output=True).stdout
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        from traffic_test import xwd_to_png  # noqa: E402
        shot.write_bytes(xwd_to_png(raw))
        result["screenshot"] = str(shot)
        # The viewer as a tester opens it, in a clean headless browser inside the
        # container (after the screenshot, as it starts a second browser).
        with VIEWER_CHECK.open("rb") as script:
            out = subprocess.run(["docker", "exec", "-i", name, "python3", "-",
                                  f"http://127.0.0.1:6080/{ENTRY_PAGE}"],
                                 stdin=script, capture_output=True, text=True, timeout=60).stdout
        try:
            result["viewer"] = json.loads(out.strip().splitlines()[-1])
        except (ValueError, IndexError):
            result["viewer"] = {"connected": False, "errors": [f"no result: {out[-300:]}"]}
        logs = subprocess.run(["docker", "logs", name], capture_output=True, text=True)
        result["x_socket_warning"] = "_XSERVTransmkdir" in logs.stdout + logs.stderr
    finally:
        subprocess.run(["docker", "stop", "-t", "3", name], capture_output=True)
    viewer = result["viewer"]
    result["passed"] = bool(result["novnc"] and result["no_cache"]
                            and result.get("vnc_greeting", "").startswith("RFB ")
                            and result["browser_processes"]
                            and result["sandbox"] and result["profile_created"]
                            and viewer.get("connected") and not viewer.get("errors")
                            and result.get("x_socket_warning") is False
                            and result.get("program") and not result.get("files_named_chrome")
                            and set(result.get("browser_process_names", {})) == {"vietbrowser"}
                            and result.get("process_named_chrome") is False)
    return result


def program_of(image: str) -> str:
    """The browser program in an image: /opt/vietbrowser/vietbrowser, or
    /opt/vietbrowser/chrome in images built before the rename."""
    found = subprocess.run(["docker", "run", "--rm", "--entrypoint", "sh", image, "-c",
                            f"test -x {PROGRAM} && echo {PROGRAM} || echo /opt/vietbrowser/chrome"],
                           capture_output=True, text=True, check=True).stdout.strip()
    return found


def profile_check(old: str, new: str) -> dict:
    """A profile kept in a volume carries over from `old` to `new` (task 4.3).

    covers: program-file-name/the-profile-survives-the-new-program-name#desktop-image-with-a-kept-profile
    """
    volume = f"vietbrowser-profile-check-{os.getpid()}"
    subprocess.run(["docker", "volume", "create", volume], check=True, capture_output=True)
    result: dict = {"old": old, "new": new, "volume": volume}
    try:
        for step, image in (("add", old), ("find", new)):
            program = program_of(image)
            started = time.time()
            with PROFILE_CHECK.open("rb") as script:
                run = subprocess.run(
                    ["docker", "run", "--rm", "-i", "--shm-size", "2g",
                     "--security-opt", "seccomp=unconfined",
                     "-v", f"{volume}:/home/vietbrowser/.config",
                     "--entrypoint", "python3", image, "-", program, step, "--headless",
                     "--user-data-dir", PROFILE_FOLDER],
                    stdin=script, capture_output=True, text=True, timeout=180)
            try:
                result[step] = json.loads(run.stdout.strip().splitlines()[-1])
            except (ValueError, IndexError):
                result[step] = {"error": f"no result: {(run.stdout + run.stderr)[-300:]}"}
            result[step]["seconds"] = round(time.time() - started, 1)
    finally:
        subprocess.run(["docker", "volume", "rm", "-f", volume], capture_output=True)
    add, find = result.get("add", {}), result.get("find", {})
    result["passed"] = bool(add.get("found") and not add.get("error")
                            and find.get("found") and not find.get("error"))
    return result


def push(image: str, repository: str) -> str:
    tag = image.split(":", 1)[1]
    remote = f"{repository}:{tag}"
    subprocess.run(["docker", "tag", image, remote], check=True)
    subprocess.run(["docker", "push", remote], check=True)
    return remote


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    b = sub.add_parser("build")
    b.add_argument("--target", default="linux-dev")
    s = sub.add_parser("smoke")
    s.add_argument("--image", default=f"{IMAGE_NAME}:latest")
    s.add_argument("--screenshot", type=Path, default=Path("desktop-image-smoke.png"))
    pr = sub.add_parser("profile")
    pr.add_argument("--old", required=True, help="image built before, e.g. vietbrowser-desktop:TAG")
    pr.add_argument("--new", default=f"{IMAGE_NAME}:latest")
    p = sub.add_parser("push")
    p.add_argument("--image", required=True, help="local image, e.g. vietbrowser-desktop:TAG")
    p.add_argument("--repository", required=True, help="private repository, e.g. USER/NAME")
    p.add_argument("--private-confirmed", action="store_true",
                   help="the repository is private (development builds are never public)")
    args = parser.parse_args(argv)
    try:
        if args.command == "build":
            build(args.target)
        elif args.command == "smoke":
            result = smoke(args.image, args.screenshot.resolve())
            print(json.dumps(result, indent=2, ensure_ascii=False))
            return 0 if result["passed"] else 1
        elif args.command == "profile":
            result = profile_check(args.old, args.new)
            print(json.dumps(result, indent=2, ensure_ascii=False))
            return 0 if result["passed"] else 1
        else:
            if not args.private_confirmed:
                raise ImageError("push only to a private repository; confirm with "
                                 "--private-confirmed")
            print(f"pushed {push(args.image, args.repository)}")
    except (ImageError, subprocess.CalledProcessError, OSError) as error:
        print(f"desktop_image.py: {error}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
