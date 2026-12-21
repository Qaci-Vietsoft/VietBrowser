#!/usr/bin/env python3
"""Open a local test page in a built browser, headless (gate F1, task 1.3).

Run it on the host, from $VB_CHROMIUM_ROOT/src, with the sandbox on:

  cd $VB_CHROMIUM_ROOT/src && python3 <repo>/fork/scripts/headless_check.py out/linux-dev

Inside the build container the browser cannot start its sandbox: Docker's
default seccomp profile blocks the user namespaces it needs ("No usable
sandbox"). Ubuntu 22.04 hosts allow them, so the check runs on the host.

Serves a small page from a local HTTP server on 127.0.0.1, loads it with
`vietbrowser --headless --dump-dom`, and checks that the page's script ran (it
writes a marker into the DOM). Also prints `vietbrowser --version`. Exits 0 only if
the marker is found.

Options:
  --no-sandbox   pass --no-sandbox to the browser (only if the container
                 cannot provide the sandbox; the result says so)
"""

from __future__ import annotations

import argparse
import http.server
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

PAGE = """<!doctype html>
<html lang="vi"><head><meta charset="utf-8"><title>VietBrowser F1</title></head>
<body><p id="static">Xin chào, Chromium</p>
<script>
  const p = document.createElement('p');
  p.id = 'marker';
  p.textContent = 'script-ran:' + (6 * 7);
  document.body.appendChild(p);
</script></body></html>
"""
MARKER = "script-ran:42"


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out_dir", help="build output directory containing vietbrowser")
    parser.add_argument("--no-sandbox", action="store_true")
    args = parser.parse_args(argv)

    chrome = Path(args.out_dir) / "vietbrowser"
    if not chrome.exists():
        print(f"headless_check: {chrome} not found", file=sys.stderr)
        return 2

    version = subprocess.run([str(chrome), "--version"], capture_output=True, text=True)
    print("version:", version.stdout.strip() or version.stderr.strip())

    with tempfile.TemporaryDirectory() as site, tempfile.TemporaryDirectory() as profile:
        Path(site, "index.html").write_text(PAGE, encoding="utf-8")
        handler = lambda *a, **k: http.server.SimpleHTTPRequestHandler(*a, directory=site, **k)
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_address[1]}/index.html"

        cmd = [str(chrome), "--headless", f"--user-data-dir={profile}",
               "--no-first-run", "--disable-gpu", "--dump-dom", url]
        if args.no_sandbox:
            cmd.insert(1, "--no-sandbox")
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
        server.shutdown()

    found = MARKER in result.stdout
    print("command:", " ".join(cmd))
    print("sandbox:", "off (--no-sandbox)" if args.no_sandbox else "on")
    print("exit code:", result.returncode)
    print("marker found:", found)
    if not found:
        print("--- stdout ---\n" + result.stdout[-2000:], file=sys.stderr)
        print("--- stderr ---\n" + result.stderr[-4000:], file=sys.stderr)
    return 0 if found else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
