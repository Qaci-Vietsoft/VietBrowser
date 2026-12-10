#!/usr/bin/env python3
"""Print the translation ID of every message in a .grd file (task 2.2).

Translation IDs in .xtb files are grit fingerprints of a message's English
text. Run this after adding or changing a VietBrowser message, and use the
IDs in the message's <translation id="..."> entries.

Usage: xtb_ids.py GRD [--src CHROMIUM_SRC]   (default $VB_CHROMIUM_ROOT/src)
"""

from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rebrand  # noqa: E402


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("grd", type=Path)
    parser.add_argument("--src", type=Path,
                        default=Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser() / "src")
    args = parser.parse_args(argv)
    for name, message_id in rebrand.message_ids(args.src, args.grd.resolve()):
        print(f"{message_id}\t{name}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
