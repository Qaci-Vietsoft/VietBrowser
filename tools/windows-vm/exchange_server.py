#!/usr/bin/env python3
"""Serve a folder to the Windows guest over HTTP: GET to download, PUT to upload.

The guest reaches it at http://10.0.2.2:PORT/ through QEMU's user network,
where 10.0.2.2 is the container itself. It listens on 127.0.0.1 only, so
nothing outside the container can reach it.

  exchange_server.py --dir /vm/exchange --port 8080
"""

import argparse
import functools
import os
import shutil
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


class Handler(SimpleHTTPRequestHandler):
    def do_PUT(self):  # noqa: N802 (http.server's name)
        root = Path(self.directory).resolve()
        target = (root / self.path.split("?")[0].lstrip("/")).resolve()
        if root not in target.parents:
            self.send_error(403)
            return
        length = int(self.headers.get("Content-Length", "0"))
        target.parent.mkdir(parents=True, exist_ok=True)
        partial = target.with_name(target.name + ".part")
        with partial.open("wb") as out:
            remaining = length
            while remaining > 0:
                chunk = self.rfile.read(min(remaining, 1 << 20))
                if not chunk:
                    break
                out.write(chunk)
                remaining -= len(chunk)
        if remaining:
            partial.unlink(missing_ok=True)
            self.send_error(400, "short upload")
            return
        os.replace(partial, target)
        self.send_response(201)
        self.send_header("Content-Length", "0")
        self.end_headers()


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--dir", required=True)
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()
    Path(args.dir).mkdir(parents=True, exist_ok=True)
    handler = functools.partial(Handler, directory=args.dir)
    ThreadingHTTPServer(("127.0.0.1", args.port), handler).serve_forever()


if __name__ == "__main__":
    shutil.os.umask(0o022)
    main()
