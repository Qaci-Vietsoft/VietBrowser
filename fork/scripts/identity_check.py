#!/usr/bin/env python3
"""End-to-end check: VietBrowser installed beside a stock Chromium (task 2.2).

covers: browser-identity/separate-application-identity#installed-beside-google-chrome
        (Linux form: beside a stock Chromium build with its own profile)

In a temporary home folder, so the user's own profiles are never touched:
  1. start the stock Chromium build without --user-data-dir, let it create
     its profile, and quit it;
  2. start VietBrowser the same way, and quit it;
  3. check that VietBrowser opened a new profile in its own user-data folder
     (~/.config/vietbrowser-dev), that the stock profile (~/.config/chromium)
     is unchanged, and that the two report different product names.
The desktop file name, window class and icon name, which give the separate
taskbar entries and default-browser choices, are checked inside the browser by
IdentityTest.LinuxIdentifiersAreVietBrowsers (vietbrowser_browser_tests).

Both browsers run with Chromium's headless Ozone platform (no display needed)
and the sandbox on, so run this on the host, not in the build container:

  identity_check.py --vietbrowser $VB_CHROMIUM_ROOT/src/out/linux-dev/vietbrowser \\
      --stock $VB_CHROMIUM_ROOT/stock-chromium-<version>/chrome

Exit status 0 when every check passes, 1 otherwise. Prints a JSON report.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

FLAGS = ["--ozone-platform=headless", "--no-first-run", "--no-default-browser-check",
         "--disable-gpu", "--password-store=basic", "about:blank"]


def snapshot(folder: Path) -> dict[str, str]:
    """sha256 of every file under folder, by relative path."""
    out = {}
    for path in sorted(p for p in folder.rglob("*") if p.is_file() and not p.is_symlink()):
        out[path.relative_to(folder).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()
    return out


def run_browser(binary: Path, env: dict[str, str], profile_dir: Path, seconds: float,
                log: Path) -> dict:
    """Start a browser, wait for its profile, let it run, then quit it with SIGTERM."""
    with log.open("wb") as out:
        proc = subprocess.Popen([str(binary), *FLAGS], env=env, stdout=out, stderr=subprocess.STDOUT,
                                start_new_session=True)
        started = time.monotonic()
        while time.monotonic() - started < 60 and not (profile_dir / "Default").is_dir():
            if proc.poll() is not None:
                break
            time.sleep(0.25)
        profile_seen = (profile_dir / "Default").is_dir()
        time.sleep(seconds)
        early_exit = proc.poll()
        if early_exit is None:
            proc.send_signal(signal.SIGTERM)
            try:
                proc.wait(timeout=30)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
        try:  # helpers (crashpad, zygotes) share the session; make sure they are gone
            os.killpg(proc.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
    return {"profile_created": profile_seen, "exited_before_quit": early_exit,
            "exit_code": proc.returncode, "log": str(log)}


def version(binary: Path) -> str:
    return subprocess.run([str(binary), "--version"], capture_output=True, text=True,
                          timeout=60).stdout.strip()


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--vietbrowser", type=Path, required=True)
    parser.add_argument("--stock", type=Path, required=True)
    parser.add_argument("--seconds", type=float, default=5.0,
                        help="how long each browser runs after creating its profile")
    parser.add_argument("--keep", action="store_true", help="keep the temporary home folder")
    args = parser.parse_args(argv)

    home = Path(tempfile.mkdtemp(prefix="vb-identity-"))
    config = home / ".config"
    env = {k: v for k, v in os.environ.items()
           if k not in ("CHROME_CONFIG_HOME", "CHROME_DESKTOP", "CHROME_USER_DATA_DIR",
                        "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "DISPLAY", "WAYLAND_DISPLAY")}
    env.update(HOME=str(home), XDG_CONFIG_HOME=str(config), XDG_CACHE_HOME=str(home / ".cache"))
    stock_dir, vb_dir = config / "chromium", config / "vietbrowser-dev"

    report: dict = {"home": str(home), "versions": {
        "stock": version(args.stock), "vietbrowser": version(args.vietbrowser)}}
    report["stock_run"] = run_browser(args.stock, env, stock_dir, args.seconds, home / "stock.log")
    stock_before = snapshot(stock_dir) if stock_dir.is_dir() else {}
    report["vietbrowser_run"] = run_browser(args.vietbrowser, env, vb_dir, args.seconds,
                                            home / "vietbrowser.log")
    stock_after = snapshot(stock_dir) if stock_dir.is_dir() else {}

    checks = {
        "stock Chromium created its profile in ~/.config/chromium":
            (stock_dir / "Default").is_dir() and (stock_dir / "Local State").is_file(),
        "VietBrowser created a new profile in ~/.config/vietbrowser-dev":
            (vb_dir / "Default").is_dir() and (vb_dir / "Local State").is_file(),
        "the stock Chromium profile is unchanged after VietBrowser ran":
            bool(stock_before) and stock_before == stock_after,
        "VietBrowser wrote no other user-data folder":
            sorted(p.name for p in config.iterdir()) == ["chromium", "vietbrowser-dev"],
        "the browsers report different product names":
            report["versions"]["stock"].startswith("Chromium ")
            and report["versions"]["vietbrowser"].startswith("VietBrowser "),
        "both browsers quit normally":
            report["stock_run"]["exited_before_quit"] is None
            and report["vietbrowser_run"]["exited_before_quit"] is None,
    }
    report["config_folders"] = sorted(p.name for p in config.iterdir()) if config.is_dir() else []
    if stock_before != stock_after:
        report["stock_profile_changes"] = sorted(
            k for k in set(stock_before) | set(stock_after) if stock_before.get(k) != stock_after.get(k))
    report["checks"] = checks
    report["passed"] = all(checks.values())
    print(json.dumps(report, indent=2, ensure_ascii=False))
    if not args.keep and report["passed"]:
        subprocess.run(["rm", "-rf", str(home)], check=False)
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
