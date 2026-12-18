#!/usr/bin/env python3
"""Record the Windows VM's screen to an MP4, from the host.

Asks QEMU's monitor for a screen dump FPS times a second and pipes each
picture into ffmpeg at a constant rate: frame N shows the screen at
start + N / FPS. A dump that comes late repeats the last picture, so the
video's time stays the wall clock's. The start time (UTC) is written next to
the video, to line captions up with the steps a guest script logs.

Stops when STOP_FILE appears, after --max-seconds, or on Ctrl+C.

  record_screen.py --out demo.mp4 --stop-file /tmp/stop [--fps 5]

Needs the VM running (winvm.py start) and ffmpeg on the host. The monitor
socket and the dump file are in $VB_WINVM_ROOT (default ~/vb-winvm), which
the VM's container sees as /vm.
"""

from __future__ import annotations

import argparse
import datetime
import os
import socket
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(os.environ.get("VB_WINVM_ROOT", Path.home() / "vb-winvm"))


class Monitor:
    """A connection to QEMU's human monitor."""

    def __init__(self, path: Path) -> None:
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(10)
        self.sock.connect(str(path))
        self._read_prompt()

    def _read_prompt(self) -> None:
        reply = b""
        while not reply.rstrip().endswith(b"(qemu)"):
            chunk = self.sock.recv(65536)
            if not chunk:
                raise ConnectionError("the monitor closed")
            reply += chunk

    def command(self, line: str) -> None:
        self.sock.sendall(line.encode() + b"\n")
        self._read_prompt()


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", required=True)
    parser.add_argument("--stop-file", required=True)
    parser.add_argument("--fps", type=float, default=5)
    parser.add_argument("--max-seconds", type=float, default=1800)
    args = parser.parse_args(argv)

    out = Path(args.out)
    stop = Path(args.stop_file)
    dump_dir = ROOT / "rec"
    dump_dir.mkdir(exist_ok=True)
    dump = dump_dir / "frame.ppm"
    monitor = Monitor(ROOT / "monitor.sock")
    encoder = subprocess.Popen(
        ["ffmpeg", "-v", "error", "-y", "-f", "image2pipe", "-c:v", "ppm",
         "-framerate", str(args.fps), "-i", "-", "-c:v", "libx264",
         "-preset", "veryfast", "-crf", "23", "-pix_fmt", "yuv420p", str(out)],
        stdin=subprocess.PIPE)
    started = time.monotonic()
    started_utc = datetime.datetime.now(datetime.timezone.utc)
    out.with_suffix(".start").write_text(started_utc.isoformat() + "\n")
    frames = late = 0
    last = b""
    try:
        while not stop.exists() and time.monotonic() - started < args.max_seconds:
            due = started + frames / args.fps
            wait = due - time.monotonic()
            if wait > 0:
                time.sleep(wait)
            if time.monotonic() - due < 1 / args.fps:
                monitor.command("screendump /vm/rec/frame.ppm")
                last = dump.read_bytes()
            else:
                late += 1
            if last:
                encoder.stdin.write(last)
            frames += 1
    except KeyboardInterrupt:
        pass
    finally:
        encoder.stdin.close()
        encoder.wait()
        dump.unlink(missing_ok=True)
    seconds = time.monotonic() - started
    print(f"{out}: {frames} frames in {seconds:.1f} s, {late} repeated, "
          f"started {started_utc.isoformat()}")
    return encoder.returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
