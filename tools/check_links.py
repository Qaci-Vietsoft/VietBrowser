#!/usr/bin/env python3
"""Check that every Markdown link in the given files resolves.

Relative links must name an existing file or directory (an optional #anchor is
ignored). http(s) links must answer a GET with a status below 400 after
redirects. Exit status is 1 if any link fails.

Usage: tools/check_links.py FILE.md [FILE.md ...] [--offline]
  --offline   check relative links only
"""

from __future__ import annotations

import re
import sys
import urllib.error
import urllib.request
from pathlib import Path

LINK = re.compile(r"(?<!!)\[[^\]]*\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
USER_AGENT = "Mozilla/5.0 (X11; Linux x86_64) link-check"


def check_url(url: str) -> str | None:
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    try:
        with urllib.request.urlopen(request, timeout=30) as response:
            response.read(1024)
            return None if response.status < 400 else f"HTTP {response.status}"
    except urllib.error.HTTPError as error:
        return f"HTTP {error.code}"
    except (urllib.error.URLError, TimeoutError, OSError) as error:
        return f"{type(error).__name__}: {getattr(error, 'reason', error)}"


def main(argv: list[str]) -> int:
    offline = "--offline" in argv
    files = [Path(a) for a in argv if a != "--offline"]
    if not files:
        print(__doc__, file=sys.stderr)
        return 2
    failures = 0
    checked = 0
    for path in files:
        text = path.read_text(encoding="utf-8")
        in_code = False
        for number, line in enumerate(text.splitlines(), 1):
            if line.lstrip().startswith("```"):
                in_code = not in_code
                continue
            if in_code:
                continue
            for target in LINK.findall(line):
                checked += 1
                if target.startswith(("http://", "https://")):
                    if offline:
                        continue
                    problem = check_url(target)
                elif target.startswith(("mailto:", "#")):
                    problem = None
                else:
                    local = (path.parent / target.split("#", 1)[0]).resolve()
                    problem = None if local.exists() else f"missing {local}"
                status = "FAIL" if problem else "ok"
                print(f"{status:4} {path}:{number} {target}" + (f"  ({problem})" if problem else ""))
                failures += bool(problem)
    print(f"{checked} links, {failures} failed", file=sys.stderr)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
