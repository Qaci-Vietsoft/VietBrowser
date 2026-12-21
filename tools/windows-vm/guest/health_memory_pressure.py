"""Real memory pressure on Windows and the Health status line
(add-health-center, task 6.2; design D6).

Browser tests run without Chromium's memory pressure monitor (content's
CreateMemoryPressureMonitor makes none under --browser-test), so this check
uses the built vietbrowser.exe through ChromeDriver, in a new profile:

  1. opens chrome://vietbrowser-health and reads its status line;
  2. takes memory in this process until Windows reports less available
     physical memory than Chromium's moderate threshold (1000 MiB,
     SystemMemoryPressureEvaluator on Windows), keeps it there, and reads the
     status line until it is "Hơi chậm" and names low memory, or for at most
     40 s;
  3. the same below the critical threshold (400 MiB), until "Đang quá tải";
  4. gives the memory back and reads the status line until the cause is gone.

The memory is committed with VirtualAlloc and written, then held in a band:
more is taken when Windows makes memory available again by paging, and some
is given back when the band's floor is crossed. Each phase has a time limit,
and the memory is always given back at the end.

Prints a JSON report on standard output. Standard library only. Run in the
guest's desktop session (health-memory-pressure.ps1):

  python -I health_memory_pressure.py --browser CHROME --chromedriver DRIVER
"""

from __future__ import annotations

import argparse
import ctypes
import json
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request
from ctypes import wintypes

MIB = 1024 * 1024
CHUNK = 128 * MIB
HEALTH_PAGE = "chrome://vietbrowser-health"
LOW_MEMORY = ("Máy đang thiếu bộ nhớ", "Your computer is low on memory")
LABELS = {
    "healthy": ("Ổn định", "Running smoothly"),
    "degraded": ("Hơi chậm", "A little slow"),
    "unhealthy": ("Đang quá tải", "Overloaded"),
}

kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
kernel32.VirtualAlloc.restype = ctypes.c_void_p
kernel32.VirtualAlloc.argtypes = [ctypes.c_void_p, ctypes.c_size_t, wintypes.DWORD, wintypes.DWORD]
kernel32.VirtualFree.restype = wintypes.BOOL
kernel32.VirtualFree.argtypes = [ctypes.c_void_p, ctypes.c_size_t, wintypes.DWORD]
MEM_COMMIT, MEM_RESERVE, MEM_RELEASE, PAGE_READWRITE = 0x1000, 0x2000, 0x8000, 0x04


class MemoryStatus(ctypes.Structure):
    _fields_ = [("dwLength", wintypes.DWORD), ("dwMemoryLoad", wintypes.DWORD),
                ("ullTotalPhys", ctypes.c_ulonglong), ("ullAvailPhys", ctypes.c_ulonglong),
                ("ullTotalPageFile", ctypes.c_ulonglong), ("ullAvailPageFile", ctypes.c_ulonglong),
                ("ullTotalVirtual", ctypes.c_ulonglong), ("ullAvailVirtual", ctypes.c_ulonglong),
                ("ullAvailExtendedVirtual", ctypes.c_ulonglong)]


def memory() -> MemoryStatus:
    status = MemoryStatus()
    status.dwLength = ctypes.sizeof(MemoryStatus)
    if not kernel32.GlobalMemoryStatusEx(ctypes.byref(status)):
        raise OSError(ctypes.get_last_error(), "GlobalMemoryStatusEx")
    return status


def available_mib() -> int:
    return memory().ullAvailPhys // MIB


class Hog:
    """Memory committed and written by this process."""

    def __init__(self) -> None:
        self.chunks: list[int] = []
        self.failed = False

    def take(self) -> bool:
        address = kernel32.VirtualAlloc(None, CHUNK, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)
        if not address:
            self.failed = True
            return False
        ctypes.memset(address, 1, CHUNK)
        self.chunks.append(address)
        return True

    def give_one(self) -> None:
        if self.chunks:
            kernel32.VirtualFree(self.chunks.pop(), 0, MEM_RELEASE)

    def touch(self, count: int) -> None:
        """Writes the oldest chunks again, so that they stay in memory."""
        for address in self.chunks[:count]:
            ctypes.memset(address, 2, CHUNK)
        self.chunks = self.chunks[count:] + self.chunks[:count]

    def hold(self, floor: int, ceiling: int) -> int:
        """One step towards available memory in [floor, ceiling] MiB."""
        available = available_mib()
        if available > ceiling:
            steps = max(1, min(8, (available - ceiling) * MIB // CHUNK))
            for _ in range(steps):
                if not self.take():
                    break
        elif available < floor:
            self.give_one()
        else:
            self.touch(2)
        return available_mib()

    def release(self) -> None:
        while self.chunks:
            self.give_one()

    @property
    def mib(self) -> int:
        return len(self.chunks) * CHUNK // MIB


class Driver:
    def __init__(self, chromedriver: str, browser: str, profile: str) -> None:
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.port = s.getsockname()[1]
        self.process = subprocess.Popen([chromedriver, f"--port={self.port}"],
                                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        deadline = time.monotonic() + 30
        while True:
            try:
                if self.call("GET", "/status").get("ready"):
                    break
            except OSError:
                pass
            if time.monotonic() > deadline:
                raise RuntimeError("ChromeDriver did not start")
            time.sleep(0.5)
        self.session = self.call("POST", "/session", {"capabilities": {"alwaysMatch": {
            "browserName": "chrome",
            "goog:chromeOptions": {"binary": browser, "args": [
                f"--user-data-dir={profile}", "--no-first-run", "--lang=vi",
                "--window-size=1280,900"]}}}})["sessionId"]

    def call(self, method: str, path: str, body: dict | None = None):
        data = json.dumps(body).encode() if body is not None else None
        request = urllib.request.Request(f"http://127.0.0.1:{self.port}{path}", data=data,
                                         method=method,
                                         headers={"Content-Type": "application/json"})
        with self.opener.open(request, timeout=120) as response:
            return json.loads(response.read()).get("value")

    def open(self, url: str) -> None:
        self.call("POST", f"/session/{self.session}/url", {"url": url})

    def status(self) -> tuple[str, str]:
        label, cause = self.call("POST", f"/session/{self.session}/execute/sync", {
            "script": "return ['status-label', 'status-cause'].map("
                      "id => document.getElementById(id).textContent.trim())",
            "args": []})
        return label, cause

    def close(self) -> None:
        try:
            self.call("DELETE", f"/session/{self.session}")
        finally:
            self.process.terminate()


def level_of(label: str) -> str:
    return next((level for level, words in LABELS.items() if label in words), "unknown")


def press(driver: Driver, hog: Hog, name: str, floor: int, ceiling: int,
          reach_limit: float, read_limit: float, expected: str) -> dict:
    """Holds available memory in [floor, ceiling] and reads the status
    until it is `expected` and names low memory."""
    started = time.monotonic()
    phase = {"phase": name, "band_mib": [floor, ceiling], "expected": expected}
    while time.monotonic() - started < reach_limit:
        available = hog.hold(floor, ceiling)
        if available <= ceiling:
            break
        if hog.failed:
            break
    available = available_mib()
    phase["band_reached"] = available <= ceiling
    phase["seconds_to_band"] = round(time.monotonic() - started, 1)
    phase["held_mib"] = hog.mib
    if not phase["band_reached"]:
        phase["available_mib"] = available
        phase["allocation_failed"] = hog.failed
        return phase
    reached = time.monotonic()
    readings = []
    while time.monotonic() - reached < read_limit:
        available = hog.hold(floor, ceiling)
        label, cause = driver.status()
        readings.append((round(time.monotonic() - reached, 1), available, label, cause))
        if cause in LOW_MEMORY and level_of(label) == expected:
            break
        time.sleep(1)
    seconds, available, label, cause = readings[-1]
    phase.update({
        "seconds_from_band_to_last_reading": seconds,
        "available_mib_at_last_reading": available,
        "status": level_of(label),
        "names_low_memory": cause in LOW_MEMORY,
        "as_expected": cause in LOW_MEMORY and level_of(label) == expected,
        "label": label,
        "cause": cause,
        "readings": len(readings),
        "lowest_available_mib": min(r[1] for r in readings),
        "highest_available_mib": max(r[1] for r in readings),
    })
    return phase


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--browser", required=True)
    parser.add_argument("--chromedriver", required=True)
    args = parser.parse_args(argv)

    total = memory().ullTotalPhys // MIB
    report = {"total_mib": total, "available_mib_before": available_mib(), "phases": []}
    hog = Hog()
    with tempfile.TemporaryDirectory(prefix="vb-pressure-") as profile:
        driver = Driver(args.chromedriver, args.browser, profile)
        try:
            driver.open(HEALTH_PAGE)
            time.sleep(5)
            label, cause = driver.status()
            report["before"] = {"status": level_of(label), "label": label, "cause": cause}
            report["phases"].append(
                press(driver, hog, "moderate", 600, 900, 180, 40, "degraded"))
            report["phases"].append(
                press(driver, hog, "critical", 200, 350, 120, 40, "unhealthy"))
        finally:
            hog.release()
        released = time.monotonic()
        after = None
        while time.monotonic() - released < 60:
            label, cause = driver.status()
            after = {"seconds": round(time.monotonic() - released, 1),
                     "available_mib": available_mib(), "status": level_of(label),
                     "label": label, "cause": cause}
            if cause not in LOW_MEMORY:
                break
            time.sleep(1)
        report["after_release"] = after
        driver.close()
    json.dump(report, sys.stdout, ensure_ascii=False, indent=2)
    print()
    phases = report["phases"]
    passed = (report["before"]["cause"] not in LOW_MEMORY
              and all(phase.get("as_expected") for phase in phases)
              and (after or {}).get("cause") not in LOW_MEMORY)
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
