#!/usr/bin/env python3
"""Caption a recording of the VM and cut it into one clip per feature.

Inputs: the video from record_screen.py, with its .start file (the UTC time
of its first frame), and the steps a guest script logged, one per line:
"UTC time<TAB>clip name or empty<TAB>caption". A step with a clip name starts
a new clip; the others continue the current one. Each caption shows from its
step to the next.

  make_demo_clips.py --video demo.mp4 --steps steps.tsv --out DIR \\
      [--pointer pointer.tsv] [--guest-ahead-seconds S] [--title TEXT]

--pointer draws the mouse pointer, which QEMU's screen dumps leave out, from
the guest's log of it: "UTC time<TAB>move or click<TAB>x<TAB>y" per line.
A click shows as a ring that spreads for 0.6 s.

--guest-ahead-seconds is how far the guest's clock runs ahead of the host's.
Writes DIR/<name>-full.mp4 (everything, captioned) and DIR/<clip>.mp4.
"""

from __future__ import annotations

import argparse
import datetime
import subprocess
import sys
import tempfile
import textwrap
from pathlib import Path

FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"


def when(text: str) -> datetime.datetime:
    # .NET writes 7 fraction digits; Python reads 6.
    text = text.strip().replace("Z", "+00:00")
    if "." in text:
        head, rest = text.split(".", 1)
        digits = rest[:len(rest) - len(rest.lstrip("0123456789"))]
        zone = rest[len(digits):]
        text = f"{head}.{digits[:6]}{zone}"
    return datetime.datetime.fromisoformat(text)


def probe(video: Path) -> tuple[int, int, float]:
    width, height, rate = subprocess.run(
        ["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
         "stream=width,height,r_frame_rate", "-of", "csv=p=0", str(video)],
        capture_output=True, text=True, check=True).stdout.strip().split(",")
    top, bottom = rate.split("/")
    return int(width), int(height), float(top) / float(bottom)


# The arrow pointer, tip at (0, 0), as Windows draws it, a little larger.
ARROW = [(0, 0), (0, 25), (6, 19), (10, 29), (14, 27), (10, 18), (18, 18)]


def draw_pointer(frame, at, clicks):
    from PIL import ImageDraw
    draw = ImageDraw.Draw(frame, "RGBA")
    for age, (cx, cy) in clicks:
        radius = 12 + 40 * age / 0.6
        alpha = int(200 * (1 - age / 0.6))
        draw.ellipse([cx - radius, cy - radius, cx + radius, cy + radius],
                     outline=(67, 56, 202, alpha), width=5)
    if at:
        x, y = at
        shape = [(x + px * 1.3, y + py * 1.3) for px, py in ARROW]
        draw.polygon(shape, fill=(255, 255, 255, 255), outline=(0, 0, 0, 255))
        draw.line(shape + [shape[0]], fill=(0, 0, 0, 255), width=2)


def render(video: Path, pointer: list, filters: list, target: Path) -> None:
    """Decodes `video`, draws the pointer on each frame, and encodes it with
    `filters` (the captions)."""
    from PIL import Image
    width, height, fps = probe(video)
    size = width * height * 3
    decoder = subprocess.Popen(
        ["ffmpeg", "-v", "error", "-i", str(video), "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
        stdout=subprocess.PIPE)
    encoder = subprocess.Popen(
        ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24",
         "-s", f"{width}x{height}", "-r", str(fps), "-i", "-", "-vf", ",".join(filters),
         "-c:v", "libx264", "-preset", "medium", "-crf", "22", "-pix_fmt", "yuv420p",
         "-movflags", "+faststart", str(target)], stdin=subprocess.PIPE)
    index = 0
    next_event = 0
    at = None
    while True:
        raw = decoder.stdout.read(size)
        if len(raw) < size:
            break
        t = index / fps
        while next_event < len(pointer) and pointer[next_event][0] <= t:
            at = pointer[next_event][2:]
            next_event += 1
        clicks = [(t - when_, (x, y)) for when_, what, x, y in pointer
                  if what == "click" and 0 <= t - when_ < 0.6]
        frame = Image.frombuffer("RGB", (width, height), raw)
        frame = frame.copy()
        draw_pointer(frame, at, clicks)
        encoder.stdin.write(frame.tobytes())
        index += 1
    encoder.stdin.close()
    if encoder.wait() or decoder.wait():
        raise RuntimeError("ffmpeg failed")


def duration(video: Path) -> float:
    return float(subprocess.run(
        ["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0",
         str(video)], capture_output=True, text=True, check=True).stdout)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--video", required=True)
    parser.add_argument("--steps", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--name", default="demo")
    parser.add_argument("--guest-ahead-seconds", type=float, default=0.0)
    parser.add_argument("--title", default="")
    parser.add_argument("--pointer")
    args = parser.parse_args(argv)

    video = Path(args.video)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    start = when(video.with_suffix(".start").read_text())
    length = duration(video)
    steps = []
    for line in Path(args.steps).read_text(encoding="utf-8-sig").splitlines():
        if not line.strip():
            continue
        stamp, clip, caption = line.split("\t", 2)
        t = (when(stamp) - start).total_seconds() - args.guest_ahead_seconds
        steps.append((max(0.0, t), clip.strip(), caption.strip()))
    if not steps:
        print("no steps", file=sys.stderr)
        return 1
    pointer = []
    if args.pointer:
        for line in Path(args.pointer).read_text(encoding="utf-8-sig").splitlines():
            if line.strip():
                stamp, what, x, y = line.split("\t")
                t = (when(stamp) - start).total_seconds() - args.guest_ahead_seconds
                pointer.append((t, what, int(x), int(y)))
        pointer.sort(key=lambda event: event[0])

    with tempfile.TemporaryDirectory() as work:
        filters = []
        for index, (t, _, caption) in enumerate(steps):
            end = steps[index + 1][0] if index + 1 < len(steps) else length
            text = Path(work, f"caption{index}.txt")
            text.write_text(textwrap.fill(caption, width=72), encoding="utf-8")
            filters.append(
                f"drawtext=fontfile={FONT}:textfile={text}:expansion=none:fontsize=34:"
                f"fontcolor=white:line_spacing=10:box=1:boxcolor=black@0.72:boxborderw=18:"
                f"x=(w-text_w)/2:y=h-text_h-56:enable='between(t,{t:.2f},{end:.2f})'")
        if args.title:
            title = Path(work, "title.txt")
            title.write_text(args.title, encoding="utf-8")
            filters.append(
                f"drawtext=fontfile={BOLD}:textfile={title}:expansion=none:fontsize=22:"
                f"fontcolor=white:box=1:boxcolor=0x4338ca@0.9:boxborderw=10:x=24:y=h-text_h-14")
        full = out / f"{args.name}-full.mp4"
        render(video, pointer, filters, full)

    starts = [(t, clip) for t, clip, _ in steps if clip]
    ends = [t for t, clip, caption in steps if clip or caption == "Hết"]
    print(f"{full}: {length:.1f} s")
    for index, (t, clip) in enumerate(starts):
        later = [e for e in ends if e > t]
        end = later[0] if later else length
        if index + 1 < len(starts):
            end = min(end, starts[index + 1][0])
        target = out / f"{clip}.mp4"
        begin = max(0.0, t - 0.5)
        subprocess.run(
            ["ffmpeg", "-v", "error", "-y", "-ss", f"{begin:.2f}",
             "-i", str(full), "-t", f"{end - begin:.2f}", "-c:v", "libx264", "-preset", "medium",
             "-crf", "22", "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(target)],
            check=True)
        print(f"{target}: {end - t:.1f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
