#!/usr/bin/env python3
"""Send one command to the QEMU monitor (/vm/monitor.sock) and print its reply.

  monitor.py "screendump /vm/screen.ppm"
  monitor.py "system_powerdown"
"""

import socket
import sys
import time


def send(command: str) -> str:
    """Send COMMAND to the monitor and return its reply, without the echo."""
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
        sock.settimeout(10)
        sock.connect("/vm/monitor.sock")
        time.sleep(0.2)
        sock.recv(65536)  # the banner and prompt
        sock.sendall(command.encode() + b"\n")
        time.sleep(0.5)
        reply = b""
        try:
            while True:
                chunk = sock.recv(65536)
                if not chunk:
                    break
                reply += chunk
                if reply.rstrip().endswith(b"(qemu)"):
                    break
        except socket.timeout:
            pass
    text = reply.decode(errors="replace").replace("\r", "")
    return "\n".join(line for line in text.split("\n")
                     if line.strip() and not line.startswith("(qemu)") and command not in line)


def main() -> int:
    command = " ".join(sys.argv[1:])
    if not command:
        print("usage: monitor.py COMMAND", file=sys.stderr)
        return 2
    print(send(command))
    return 0


if __name__ == "__main__":
    sys.exit(main())
