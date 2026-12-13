#!/usr/bin/env python3
"""Run PowerShell in the Windows guest over WinRM and print its output.

  winrm_run.py 'Get-ComputerInfo | Select-Object OsName'
  winrm_run.py --file /vm/exchange/script.ps1
  winrm_run.py --wait 1800      wait up to 1800 s for WinRM to answer, then exit

The account and password come from /vm/credentials (written by
fork/scripts/winvm.py when the machine was created). WinRM listens in the
guest on port 5985, forwarded by QEMU to the container's own port 5985; the
connection never leaves the container. Exit code: the script's.
"""

import argparse
import base64
import hashlib
import html
import re
import sys
import time
from pathlib import Path

import winrm

ERROR_RECORD = re.compile(r'<S S="Error">(.*?)</S>', re.DOTALL)
ESCAPE = re.compile(r"_x([0-9A-Fa-f]{4})_")


def session() -> winrm.Session:
    user = open("/vm/credentials/user").read().strip()
    password = open("/vm/credentials/password").read().strip()
    return winrm.Session("http://127.0.0.1:5985/wsman", auth=(user, password),
                         transport="basic", read_timeout_sec=3700,
                         operation_timeout_sec=3600)


def run_ps(sess: winrm.Session, script: str) -> winrm.Response:
    """Run SCRIPT in PowerShell. (Ubuntu 22.04's pywinrm 0.3 fails in its
    own run_ps when PowerShell writes anything to the error stream.)"""
    encoded = base64.b64encode(script.encode("utf_16_le")).decode("ascii")
    return sess.run_cmd("powershell.exe", ["-NoProfile", "-NonInteractive",
                                           "-ExecutionPolicy", "Bypass",
                                           "-EncodedCommand", encoded])


def error_text(raw: bytes) -> str:
    """The error records of PowerShell's CLIXML error stream, as text.

    Progress records, which PowerShell also writes there, are left out.
    """
    text = raw.decode("utf-8", errors="replace")
    if not text.startswith("#< CLIXML"):
        return text
    lines = (ESCAPE.sub(lambda m: chr(int(m.group(1), 16)), html.unescape(record))
             for record in ERROR_RECORD.findall(text))
    return "".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("script", nargs="?")
    parser.add_argument("--file")
    parser.add_argument("--wait", type=int)
    args = parser.parse_args()

    if args.wait is not None:
        deadline = time.monotonic() + args.wait
        while time.monotonic() < deadline:
            try:
                result = run_ps(session(), "$env:COMPUTERNAME")
                if result.status_code == 0:
                    print(result.std_out.decode(errors="replace").strip())
                    return 0
            except Exception:  # noqa: BLE001 (any failure means not ready yet)
                pass
            time.sleep(10)
        print("winrm_run.py: WinRM did not answer", file=sys.stderr)
        return 1

    script = open(args.file, encoding="utf-8").read() if args.file else args.script
    if not script:
        parser.error("give a script or --file")
    if len(script) > 2000:
        # WinRM passes the script on a command line (at most 8191 characters,
        # UTF-16 and base64): hand a long one over through the exchange folder.
        name = "_scripts/" + hashlib.sha256(script.encode()).hexdigest()[:16] + ".ps1"
        target = Path("/vm/exchange") / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(script, encoding="utf-8-sig")
        script = (f"$p = Join-Path $env:TEMP '{target.name}'; "
                  f"Invoke-WebRequest -UseBasicParsing http://10.0.2.2:8080/{name} -OutFile $p; "
                  "& $p; exit $LASTEXITCODE")
    result = run_ps(session(), script)
    sys.stdout.write(result.std_out.decode("utf-8", errors="replace"))
    err = error_text(result.std_err)
    if err.strip():
        sys.stderr.write(err)
    return result.status_code


if __name__ == "__main__":
    sys.exit(main())
