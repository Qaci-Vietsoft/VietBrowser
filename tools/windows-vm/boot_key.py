#!/usr/bin/env python3
"""Press a key at the Windows ISO's "Press any key to boot from CD or DVD" prompt.

That prompt is light text in the top left of an otherwise black screen, shown
for about five seconds. A key pressed at any other time can wait in the
keyboard buffer until Windows Setup starts, where a space presses Setup's
Cancel button. So this looks at the screen about once a second and presses
the space bar only while the screen looks like the prompt, then stops once
the prompt has gone.

  boot_key.py [--timeout 180]
"""

import argparse
import sys
import time
from pathlib import Path

import monitor

DUMP = Path("/vm/boot-key.ppm")
# The prompt's line of text, at the top of the screen.
TEXT_ROWS = 48
# Brighter than this, in any channel, counts as drawn.
DARK = 40


def read_ppm(data: bytes) -> tuple[int, int, bytes]:
    parts = data.split(maxsplit=4)
    if len(parts) < 5 or parts[0] != b"P6":
        raise ValueError("not a binary PPM")
    return int(parts[1]), int(parts[2]), parts[4]


def looks_like_prompt(width: int, height: int, pixels: bytes) -> bool:
    """True when something is drawn in the top rows and nothing below them."""
    stride = width * 3
    text = False
    for y in range(0, height, 2):
        row = pixels[y * stride:(y + 1) * stride]
        if row and max(row) > DARK:
            if y >= TEXT_ROWS:
                return False
            text = True
    return text


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--timeout", type=int, default=180)
    args = parser.parse_args()
    deadline = time.monotonic() + args.timeout
    pressed = False
    while time.monotonic() < deadline:
        try:
            monitor.send(f"screendump {DUMP}")
            time.sleep(0.3)
            width, height, pixels = read_ppm(DUMP.read_bytes())
        except (OSError, ValueError):
            time.sleep(1)
            continue
        if looks_like_prompt(width, height, pixels):
            monitor.send("sendkey spc")
            print("boot_key.py: pressed the space bar at the boot prompt", flush=True)
            pressed = True
            time.sleep(3)
        elif pressed:
            break
        else:
            time.sleep(0.5)
    DUMP.unlink(missing_ok=True)
    if not pressed:
        print("boot_key.py: no boot prompt seen", file=sys.stderr)
    return 0 if pressed else 1


if __name__ == "__main__":
    sys.exit(main())
