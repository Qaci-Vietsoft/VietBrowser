"""Memory pressure on demand, for the Health demo video (health-demo.ps1).

Reads one word from CONTROL_FILE, twice a second, and holds Windows'
available physical memory to match it, with health_memory_pressure.py's Hog:

  none       gives every chunk back (the start)
  moderate   600 to 900 MiB available: under Chromium's moderate threshold
  critical   150 to 280 MiB available: under its critical threshold,
             with room for Windows giving some back
  quit       gives everything back and ends

  python -I health_demo_hog.py CONTROL_FILE
"""

from __future__ import annotations

import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from health_memory_pressure import Hog  # noqa: E402

BANDS = {"moderate": (600, 900), "critical": (150, 280)}


def main(control: Path) -> int:
    hog = Hog()
    try:
        while True:
            word = control.read_text().strip() if control.exists() else "none"
            if word == "quit":
                return 0
            if word in BANDS:
                hog.hold(*BANDS[word])
            else:
                hog.release()
            time.sleep(0.5)
    finally:
        hog.release()


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1])))
