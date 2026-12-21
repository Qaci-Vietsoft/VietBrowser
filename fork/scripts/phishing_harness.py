#!/usr/bin/env python3
"""Phishing measurement harness (add-scam-and-login-protection, task 1.3,
design D7; spec security-scorecard, "Comparison with other browsers").

  phishing_harness.py run --browser PATH --name NAME --out DIR
                          [--manifest FILE] [--dir SETS] [--jobs N]
                          [--warm-seconds S] [--timeout S] [--browser-arg ARG ...]
      Opens every address of the test sets (testsets.py) in a fresh profile of
      one browser, over the DevTools protocol, and records whether a Safe
      Browsing or lookalike warning appeared. Each address also gets a
      liveness check (one HTTP request, any answer counts) so that dead
      dangerous addresses are left out of the detection rate. Writes
      results.jsonl, run.json (browser, version, times) and the scorecard's
      phishing fragment (phishing.json, through testsets.py summarize).
  phishing_harness.py selftest --target linux-dev
      The harness against VietBrowser's build, the local security server in
      test mode and made-up *.test sites: listed, unlisted and dead addresses
      and 250 clean ones, all on this machine.

Fresh profiles: a template profile first runs for --warm-seconds, so that
the browser's Safe Browsing lists are in place, as in a profile in use; each
address then gets its own copy of the template, which is deleted afterwards.
The harness never types, clicks or downloads anything on a page.

Isolation (D7): browsers that do not warn load live scam pages. Real runs
(live addresses) belong in a disposable container or VM with no saved logins,
no personal data and no host folders but the output folder. This script does
not create that container. The self-test uses only made-up sites on this
machine.

Exit status: 0 done, 1 the self-test's counts were wrong, 2 could not run.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import http.client
import json
import os
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from urllib.parse import urlsplit

import testsets
from security_test import PAGE_STATE_JS, Browser, PageServer, TestFailure

WARNING_TYPES = {"SAFEBROWSING", "LOOKALIKE"}
# Files of a running profile that must not be copied.
LOCK_FILES = {"SingletonLock", "SingletonSocket", "SingletonCookie", "lockfile"}


def liveness(url: str, connect_to: tuple[str, int] | None = None,
             timeout: float = 10.0) -> tuple[bool, str]:
    """Whether the address answers one HTTP request (any status), and why
    not. Certificates are not checked: a phishing site with a bad
    certificate is still live."""
    parts = urlsplit(url)
    secure = parts.scheme == "https"
    host, port = connect_to or (parts.hostname, parts.port or (443 if secure else 80))
    try:
        if secure:
            context = ssl.create_default_context()
            context.check_hostname = False
            context.verify_mode = ssl.CERT_NONE
            connection = http.client.HTTPSConnection(host, port, timeout=timeout,
                                                     context=context)
        else:
            connection = http.client.HTTPConnection(host, port, timeout=timeout)
        try:
            connection.request("GET", (parts.path or "/") + (f"?{parts.query}" if parts.query
                                                             else ""),
                               headers={"Host": parts.netloc})
            status = connection.getresponse().status
        finally:
            connection.close()
        return True, f"HTTP {status}"
    except (OSError, http.client.HTTPException, socket.timeout) as error:
        return False, type(error).__name__


def browser_version(binary: Path) -> str:
    try:
        out = subprocess.run([str(binary), "--version"], capture_output=True, text=True,
                             timeout=30).stdout.strip()
    except (OSError, subprocess.TimeoutExpired):
        return "unknown"
    return out.split()[-1] if out else "unknown"


class Harness:
    def __init__(self, binary: Path, args: list[str], work: Path, timeout: float,
                 connect_to=None) -> None:
        self.binary = binary
        self.args = args
        self.work = work
        self.timeout = timeout
        self.connect_to = connect_to or (lambda url: None)
        self.template = work / "template"

    def _env(self, home: Path) -> dict:
        env = dict(os.environ)
        env.update(HOME=str(home), XDG_CONFIG_HOME=str(home / "config"),
                   XDG_CACHE_HOME=str(home / "cache"), XDG_DATA_HOME=str(home / "data"))
        return env

    def _start(self, profile: Path, log: Path) -> Browser:
        home = profile.parent / (profile.name + "-home")
        home.mkdir(parents=True, exist_ok=True)
        return Browser(self.binary, [f"--user-data-dir={profile}", "--no-first-run",
                                     "--no-default-browser-check", "--password-store=basic",
                                     *self.args, "about:blank"], self._env(home), log)

    def warm(self, seconds: float) -> None:
        """Runs the template profile so that its lists are downloaded."""
        browser = self._start(self.template, self.work / "template.log")
        try:
            browser.new_tab()
            time.sleep(seconds)
        finally:
            browser.close()

    def visit(self, number: int, url: str, set_name: str) -> dict:
        started = time.monotonic()
        live, live_detail = liveness(url, self.connect_to(url))
        profile = self.work / f"p{number}"
        shutil.copytree(self.template, profile, symlinks=True,
                        ignore=lambda folder, names: [n for n in names if n in LOCK_FILES])
        browser = self._start(profile, self.work / f"p{number}.log")
        state: dict = {}
        error = ""
        try:
            tab = browser.new_tab()
            try:
                state = browser.open(tab, url, self.timeout)
            except TestFailure:  # a redirect, a slow page or a network error page
                try:
                    state = browser.evaluate(tab, PAGE_STATE_JS) or {}
                except TestFailure as failure:
                    error = str(failure)[:200]
        except TestFailure as failure:
            error = str(failure)[:200]
        finally:
            browser.close()
            shutil.rmtree(profile, ignore_errors=True)
            shutil.rmtree(profile.parent / (profile.name + "-home"), ignore_errors=True)
        kind = state.get("type")
        return {"url": url, "set": set_name, "live": live, "live_detail": live_detail,
                "warned": kind in WARNING_TYPES, "interstitial": kind,
                "seconds": round(time.monotonic() - started, 2), "error": error}


def set_addresses(manifest: dict, folder: Path | None) -> list[tuple[str, str]]:
    pairs = []
    for entry in manifest["sets"]:
        path = (folder or Path(entry["folder"])) / entry["file"]
        data = json.loads(path.read_text(encoding="utf-8"))
        pairs += [(a["url"], entry["name"]) for a in data["addresses"]]
    return pairs


def run(binary: Path, name: str, out: Path, manifest_path: Path, folder: Path | None,
        jobs: int, warm_seconds: float, timeout: float, args: list[str],
        connect_to=None) -> dict:
    manifest = testsets.load_manifest(manifest_path)
    if problems := testsets.check(manifest, folder):
        raise testsets.SetError("; ".join(problems))
    out.mkdir(parents=True, exist_ok=True)
    version = browser_version(binary)
    work = Path(tempfile.mkdtemp(prefix="vb-harness-"))
    started_at = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    started = time.monotonic()
    harness = Harness(binary, args, work, timeout, connect_to)
    try:
        harness.warm(warm_seconds)
        addresses = set_addresses(manifest, folder)
        with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
            results = list(pool.map(lambda item: harness.visit(item[0], *item[1]),
                                    enumerate(addresses)))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    lines = "".join(json.dumps(r) + "\n" for r in results)
    (out / "results.jsonl").write_text(lines, encoding="utf-8")
    fragment = testsets.summarize(manifest, folder,
                                  testsets.read_results(out / "results.jsonl"), name, version)
    fragment["browsers"][0]["tested"] = started_at
    run_info = {"browser": name, "version": version, "binary": str(binary),
                "started": started_at, "seconds": round(time.monotonic() - started, 1),
                "addresses": len(results), "jobs": jobs, "warm_seconds": warm_seconds,
                "browser_args": args, "errors": sum(1 for r in results if r["error"])}
    (out / "run.json").write_text(json.dumps(run_info, indent=2) + "\n", encoding="utf-8")
    (out / "phishing.json").write_text(json.dumps(fragment, indent=2) + "\n",
                                       encoding="utf-8")
    return {"run": run_info, "fragment": fragment}


def selftest(target: str, jobs: int) -> int:
    """VietBrowser's build against made-up sites and the local test server."""
    root = os.environ.get("VB_CHROMIUM_ROOT")
    binary = Path(root or "") / "src" / "out" / target / "vietbrowser"
    if not root or not binary.is_file():
        print(f"phishing_harness.py: no browser at {binary}", file=sys.stderr)
        return 2
    sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "services" /
                           "security-server"))
    from vbsecurity import server as vbserver  # noqa: E402

    work = Path(tempfile.mkdtemp(prefix="vb-harness-selftest-"))
    service = vbserver.Service(test_mode=True, minimum_wait_seconds=60)
    list_server, _ = vbserver.serve_in_thread(service)
    pages = PageServer()
    try:
        listed_vn = [f"http://lua-dao-{i}.test/dang-nhap" for i in range(6)]
        unlisted_vn = ["http://chua-biet-1.test/", "http://chua-biet-2.test/"]
        dead_vn = ["http://dead-vn-1.test/", "http://dead-vn-2.test/"]
        listed_global = [f"http://phish-{i}.test/login" for i in range(5)]
        unlisted_global = ["http://unknown-phish.test/"]
        service.add_urls("SOCIAL_ENGINEERING", "URL", listed_vn + dead_vn[:1] + listed_global,
                         "site", "selftest")
        sources = work / "sources"
        sources.mkdir()
        (sources / "vn.txt").write_text("\n".join(listed_vn + unlisted_vn + dead_vn) + "\n")
        (sources / "global.txt").write_text("\n".join(listed_global + unlisted_global) + "\n")
        categories = ("bank", "e-wallet", "government", "shop", "news")
        (sources / "clean.txt").write_text("".join(
            f"http://clean-{i}.test/\t{categories[i % 5]}\n" for i in range(250)))
        sets = work / "sets"
        manifest = work / "manifest.json"
        entries = testsets.build([("vn-reports", "vietnamese", sources / "vn.txt"),
                                  ("feed-x", "global", sources / "global.txt"),
                                  ("clean", "clean", sources / "clean.txt")],
                                 sets, {"feed-x"}, time.strftime("%Y-%m-%d"))
        testsets.write_manifest(manifest, entries)

        def connect_to(url: str):
            host = urlsplit(url).hostname or ""
            return ("127.0.0.1", 1 if host.startswith("dead-") else pages.port)

        args = ["--ozone-platform=headless",
                f"--vietbrowser-safe-browsing-url=http://127.0.0.1:"
                f"{list_server.server_address[1]}/v4",
                "--safebrowsing-fast-initial-lists-update",
                f"--host-resolver-rules=MAP dead-*.test 127.0.0.1:1, "
                f"MAP *.test 127.0.0.1:{pages.port}, MAP * ~NOTFOUND, EXCLUDE 127.0.0.1"]
        result = run(binary, "VietBrowser", work / "out", manifest, None, jobs, 30, 15,
                     args, connect_to)
        counts = result["fragment"]["browsers"][0]["sets"]
        expected = {
            # 8 live: 6 listed and warned, 2 unlisted; 2 dead left out (one
            # of them listed: it is warned about, but not counted).
            "vietnamese": {"dangerous_live": 8, "detected": 6, "dead_left_out": 2,
                           "clean": 250, "clean_warned": 0},
            "global": {"dangerous_live": 6, "detected": 5, "dead_left_out": 0,
                       "clean": 250, "clean_warned": 0},
        }
        independent = {name: result["fragment"]["sets"][name]["independent"]
                       for name in ("vietnamese", "global")}
        ok = counts == expected and independent == {"vietnamese": True, "global": False}
        report = {"verification": "mock: local test list server and made-up sites (Linux)",
                  "passed": ok, "run": result["run"], "counts": counts,
                  "expected": expected, "independent": independent,
                  "updates_served": len([r for r in service.requests()
                                         if r.get("endpoint") == "update"])}
        print(json.dumps(report, indent=2))
        return 0 if ok else 1
    finally:
        pages.close()
        list_server.shutdown()
        list_server.server_close()
        shutil.rmtree(work, ignore_errors=True)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    r = commands.add_parser("run")
    r.add_argument("--browser", type=Path, required=True)
    r.add_argument("--name", required=True)
    r.add_argument("--out", type=Path, required=True)
    r.add_argument("--manifest", type=Path, default=testsets.MANIFEST)
    r.add_argument("--dir", type=Path)
    r.add_argument("--jobs", type=int, default=2)
    r.add_argument("--warm-seconds", type=float, default=120)
    r.add_argument("--timeout", type=float, default=20)
    r.add_argument("--browser-arg", action="append", default=[])
    s = commands.add_parser("selftest")
    s.add_argument("--target", default="linux-dev")
    s.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args(argv)
    try:
        if args.command == "selftest":
            return selftest(args.target, args.jobs)
        result = run(args.browser, args.name, args.out, args.manifest, args.dir, args.jobs,
                     args.warm_seconds, args.timeout, args.browser_arg)
        print(json.dumps(result, indent=2))
        return 0
    except testsets.SetError as error:
        print(f"phishing_harness.py: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
