#!/usr/bin/env python3
"""Run the VietBrowser Windows test VM (establish-chromium-fork task 7.1).

A Windows 11 virtual machine in a container (tools/windows-vm): QEMU with KVM,
UEFI Secure Boot and a software TPM. Its files live in $VB_WINVM_ROOT
(default ~/vb-winvm), outside this repository:

  disk.qcow2, OVMF_VARS.fd, tpm/   the machine
  iso/                             the Windows ISO (downloaded separately)
  credentials/user, password       the guest's administrator (mode 600)
  unattend.iso                     the unattended-install disc
  exchange/                        files shared with the guest over HTTP:
                                   http://10.0.2.2:8080/ from inside Windows

Usage:
  winvm.py image                       build the container image
  winvm.py install --iso ISO           create the machine and install Windows
  winvm.py start [--cpus N] [--memory 16G]
  winvm.py stop                        shut Windows down, then remove the container
  winvm.py status
  winvm.py wait [--timeout S]          wait until WinRM answers
  winvm.py screenshot OUT.png          capture the screen (QEMU monitor)
  winvm.py ps -- SCRIPT                run PowerShell in the guest (WinRM)
  winvm.py ps --file SCRIPT.ps1
  winvm.py job NAME --file SCRIPT.ps1 [--interactive]
                                       run a long script as a scheduled task:
                                       as SYSTEM, or with --interactive in the
                                       signed-in desktop session (GUI tests)
  winvm.py job-wait NAME [--timeout S] wait for it; its log is copied to
                                       exchange/_logs/NAME.log
  winvm.py toolchain-scripts           put depot_tools' toolchain packaging
                                       scripts in exchange/_toolchain, for
                                       tools/windows-vm/guest/package-toolchain.ps1
  winvm.py toolchain-install           move the packaged toolchain zip to
                                       $VB_CHROMIUM_ROOT/win-toolchain, write
                                       its env file for build.py and unpack it
                                       (build/vs_toolchain.py update)
  winvm.py stage-build CONFIG TARGET... [--extra FILE]
                                       pack the targets' runtime files (gn desc
                                       runtime_deps) as exchange/_builds/CONFIG.tar;
                                       tools/windows-vm/guest/unpack-build.ps1
                                       puts it at C:\vb\src in the guest
  winvm.py smoke                       install the staged build in the guest and
                                       run smoke_test.py against it, in the
                                       desktop session; report in
                                       exchange/_results/smoke-windows.json
  winvm.py program-name --previous INSTALLER
                                       the program file's name and the profile
                                       across the rename: stage the previous
                                       build's installer and the checks in
                                       exchange/_program, then run
                                       tools/windows-vm/guest/program-name-check.ps1
                                       in the desktop session; report in
                                       exchange/_results/program-name-windows.json
  winvm.py gtest NAME BINARY [--interactive] [--filter F] [--jobs N]
                                       run a gtest binary of the staged build as
                                       a job; its summary JSON is copied to
                                       exchange/_results/NAME.json

Setting up the machine, once, after install (each guest script is
idempotent):
  winvm.py job build-tools --file tools/windows-vm/guest/install-build-tools.ps1
  winvm.py toolchain-scripts
  winvm.py job package-toolchain --file tools/windows-vm/guest/package-toolchain.ps1
  winvm.py toolchain-install
  winvm.py job install-vietnamese --file tools/windows-vm/guest/install-vietnamese.ps1
The Vietnamese language pack is for the browser tests that start the browser
with Vietnamese among the system's languages (Windows leaves a language out
of that list until its pack is installed).

Testing a build:
  build.py win-dev chrome mini_installer chromedriver vietbrowser_unittests \\
      vietbrowser_browser_tests
  winvm.py stage-build win-dev //chrome:chrome //vietbrowser/test:vietbrowser_unittests \\
      //vietbrowser/test:vietbrowser_browser_tests //chrome/test/chromedriver:chromedriver \\
      --extra mini_installer.exe --extra chromedriver.exe
  winvm.py job unpack-build --file tools/windows-vm/guest/unpack-build.ps1
  winvm.py smoke
  winvm.py gtest unittests vietbrowser_unittests.exe --interactive
  winvm.py gtest browser-tests vietbrowser_browser_tests.exe --interactive --jobs 1
The browser tests need the desktop session (--interactive), one at a time.

The screen is also on VNC at 127.0.0.1:15900 and RDP at 127.0.0.1:13389 on
this host, for a person to look at.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import re
import secrets
import shutil
import string
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TOOLS = REPO / "tools" / "windows-vm"
IMAGE_NAME = "vietbrowser-winvm"
CONTAINER = "vb-winvm"
USER = "vb"
MIN_FREE_GB = 60


class VmError(Exception):
    pass


def root() -> Path:
    return Path(os.environ.get("VB_WINVM_ROOT", Path.home() / "vb-winvm"))


def image_tag() -> str:
    digest = hashlib.sha256()
    for name in sorted(p.name for p in TOOLS.iterdir() if p.is_file()):
        digest.update(name.encode() + b"\0" + (TOOLS / name).read_bytes())
    return f"{IMAGE_NAME}:{digest.hexdigest()[:12]}"


def docker(*args: str, check: bool = True, capture: bool = False) -> subprocess.CompletedProcess:
    return subprocess.run(["docker", *args], check=check, text=True,
                          capture_output=capture)


def build_image() -> str:
    tag = image_tag()
    if docker("image", "inspect", tag, check=False, capture=True).returncode == 0:
        print(f"Image {tag} is present.", file=sys.stderr)
        return tag
    docker("build", "--tag", tag, str(TOOLS))
    return tag


def container_state() -> str:
    result = docker("inspect", "--format", "{{.State.Status}}", CONTAINER,
                    check=False, capture=True)
    return result.stdout.strip() if result.returncode == 0 else "absent"


def check_disk() -> None:
    free = shutil.disk_usage(root() if root().exists() else root().parent).free / 1e9
    if free < MIN_FREE_GB:
        raise VmError(f"only {free:.0f} GB free; at least {MIN_FREE_GB} GB must stay free")


def in_image(tag: str, *command: str) -> None:
    """Run a one-off command in the image with the machine folder at /vm."""
    docker("run", "--rm", "--network", "none", "--user", f"{os.getuid()}:{os.getgid()}",
           "--volume", f"{root()}:/vm", tag, *command)


def unattend_xml(password: str) -> str:
    text = (TOOLS / "autounattend.xml.in").read_text(encoding="utf-8")
    return text.replace("@USER@", USER).replace("@PASSWORD@", password)


def new_password() -> str:
    alphabet = string.ascii_letters + string.digits
    # Upper, lower and digits, as Windows' complexity rule asks.
    while True:
        value = "".join(secrets.choice(alphabet) for _ in range(20))
        if (any(c.isupper() for c in value) and any(c.islower() for c in value)
                and any(c.isdigit() for c in value)):
            return value


def start_container(tag: str, cpus: int, memory: str, install_iso: str | None) -> None:
    if container_state() != "absent":
        raise VmError(f"container {CONTAINER} exists ({container_state()}); run winvm.py stop")
    env = ["--env", f"VB_VM_CPUS={cpus}", "--env", f"VB_VM_MEMORY={memory}"]
    if install_iso:
        env += ["--env", "VB_VM_INSTALL=1", "--env", f"VB_VM_ISO={install_iso}"]
    # Run as this user, with the group that owns /dev/kvm, so every file in
    # the machine folder stays the user's own.
    kvm_group = os.stat("/dev/kvm").st_gid
    docker("run", "--detach", "--name", CONTAINER, "--label", "vietbrowser.winvm=1",
           "--user", f"{os.getuid()}:{os.getgid()}", "--group-add", str(kvm_group),
           "--device", "/dev/kvm", "--volume", f"{root()}:/vm",
           "--publish", "127.0.0.1:15900:5900", "--publish", "127.0.0.1:13389:3389",
           *env, tag)
    print(f"Started {CONTAINER}: {cpus} processors, {memory}"
          + (f", installing from {install_iso}" if install_iso else ""))


def cmd_install(args: argparse.Namespace) -> int:
    check_disk()
    iso = Path(args.iso).resolve()
    if not iso.is_file():
        raise VmError(f"no ISO at {iso}")
    if root() not in iso.parents:
        raise VmError(f"put the ISO under {root()} (for example {root() / 'iso'})")
    if (root() / "disk.qcow2").exists() and not args.force:
        raise VmError(f"{root() / 'disk.qcow2'} exists; add --force to start over")
    tag = build_image()
    root().mkdir(parents=True, exist_ok=True)
    for stale in ("disk.qcow2", "OVMF_VARS.fd"):
        (root() / stale).unlink(missing_ok=True)
    shutil.rmtree(root() / "tpm", ignore_errors=True)

    creds = root() / "credentials"
    creds.mkdir(mode=0o700, exist_ok=True)
    password = new_password()
    for name, value in (("user", USER), ("password", password)):
        path = creds / name
        path.write_text(value + "\n")
        path.chmod(0o600)

    media = root() / "unattend"
    shutil.rmtree(media, ignore_errors=True)
    (media / "vbvm").mkdir(parents=True)
    (media / "autounattend.xml").write_text(unattend_xml(password), encoding="utf-8")
    shutil.copy(TOOLS / "firstlogon.ps1", media / "vbvm" / "firstlogon.ps1")
    in_image(tag, "genisoimage", "-quiet", "-J", "-r", "-V", "UNATTEND",
             "-o", "/vm/unattend.iso", "/vm/unattend")
    in_image(tag, "qemu-img", "create", "-q", "-f", "qcow2", "/vm/disk.qcow2", args.disk_size)
    start_container(tag, args.cpus, args.memory, str(iso.relative_to(root())))
    print("Windows is installing. Follow it with: winvm.py screenshot OUT.png; "
          "then winvm.py wait")
    return 0


def cmd_start(args: argparse.Namespace) -> int:
    if not (root() / "disk.qcow2").exists():
        raise VmError("no machine yet; run winvm.py install")
    start_container(build_image(), args.cpus, args.memory, None)
    return 0


def cmd_stop(args: argparse.Namespace) -> int:
    state = container_state()
    if state == "absent":
        print("not running")
        return 0
    if state == "running":
        docker("exec", CONTAINER, "python3", "/opt/vbvm/monitor.py", "system_powerdown",
               check=False, capture=True)
        deadline = time.monotonic() + args.timeout
        while time.monotonic() < deadline and container_state() == "running":
            time.sleep(5)
        if container_state() == "running":
            print(f"Windows did not shut down within {args.timeout} s; stopping QEMU",
                  file=sys.stderr)
            docker("stop", "--time", "30", CONTAINER, check=False, capture=True)
    docker("rm", CONTAINER, check=False, capture=True)
    print("stopped")
    return 0


def cmd_status(args: argparse.Namespace) -> int:
    state = container_state()
    print(f"container {CONTAINER}: {state}")
    if state == "running":
        result = docker("exec", CONTAINER, "python3", "/opt/vbvm/winrm_run.py", "--wait", "1",
                        check=False, capture=True)
        print("WinRM: " + ("answers, computer " + result.stdout.strip()
                           if result.returncode == 0 else "not answering"))
    return 0


def cmd_wait(args: argparse.Namespace) -> int:
    started = time.monotonic()
    code = docker("exec", CONTAINER, "python3", "/opt/vbvm/winrm_run.py", "--wait",
                  str(args.timeout), check=False).returncode
    print(f"waited {time.monotonic() - started:.0f} s")
    return code


def ppm_to_png(data: bytes) -> bytes:
    parts = data.split(maxsplit=4)
    if parts[0] != b"P6":
        raise VmError("unexpected screendump format")
    width, height, pixels = int(parts[1]), int(parts[2]), parts[4]
    rows = b"".join(b"\0" + pixels[y * width * 3:(y + 1) * width * 3] for y in range(height))

    def chunk(kind: bytes, body: bytes) -> bytes:
        return (struct.pack(">I", len(body)) + kind + body
                + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF))

    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))


def cmd_screenshot(args: argparse.Namespace) -> int:
    docker("exec", CONTAINER, "python3", "/opt/vbvm/monitor.py", "screendump /vm/screen.ppm",
           capture=True)
    time.sleep(1)
    ppm = root() / "screen.ppm"
    Path(args.out).write_bytes(ppm_to_png(ppm.read_bytes()))
    print(args.out)
    return 0


def cmd_ps(args: argparse.Namespace) -> int:
    command = ["docker", "exec", CONTAINER, "python3", "/opt/vbvm/winrm_run.py"]
    if args.file:
        target = root() / "exchange" / "_scripts" / Path(args.file).name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(args.file, target)
        command += ["--file", f"/vm/exchange/_scripts/{target.name}"]
    else:
        script = " ".join(args.script).strip()
        if script.startswith("-- "):
            script = script[3:]
        command.append(script)
    return subprocess.run(command).returncode


JOB_NAME = re.compile(r"^[a-z0-9][a-z0-9-]{0,39}$")


def job_launcher(name: str, interactive: bool, elevated: bool = True) -> str:
    """PowerShell that fetches C:\\vb\\jobs\\NAME.ps1 and starts it as a task.

    An interactive job runs with the user's administrator rights unless
    `elevated` is false: then it runs as the user's ordinary desktop programs
    do (the browser relaunches itself without the rights when started with
    them, and Windows ignores the user's own App Paths entries there).

    The task runs NAME.ps1 with its output in C:\\vb\\logs\\NAME.log, then
    writes the exit code to NAME.exit and uploads the log to the exchange
    folder (_logs/NAME.log). A WinRM session cannot outlive an hour or show
    a window; a scheduled task can do both.
    """
    if interactive:
        level = "Highest" if elevated else "Limited"
        principal = (f"New-ScheduledTaskPrincipal -UserId '{USER}' "
                     f"-LogonType Interactive -RunLevel {level}")
    else:
        principal = ("New-ScheduledTaskPrincipal -UserId 'SYSTEM' "
                     "-LogonType ServiceAccount -RunLevel Highest")
    return f"""$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
New-Item -ItemType Directory -Force C:\\vb\\jobs, C:\\vb\\logs | Out-Null
Invoke-WebRequest -UseBasicParsing http://10.0.2.2:8080/_jobs/{name}.ps1 -OutFile C:\\vb\\jobs\\{name}.ps1
Remove-Item -ErrorAction SilentlyContinue C:\\vb\\logs\\{name}.log, C:\\vb\\logs\\{name}.exit
$cmd = "@echo off`r`n" +
  "powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\\vb\\jobs\\{name}.ps1 > C:\\vb\\logs\\{name}.log 2>&1`r`n" +
  "set code=%ERRORLEVEL%`r`n" +
  "curl.exe -s -T C:\\vb\\logs\\{name}.log http://10.0.2.2:8080/_logs/{name}.log`r`n" +
  ">C:\\vb\\logs\\{name}.exit echo %code%`r`n"
Set-Content -Encoding ascii -Path C:\\vb\\jobs\\{name}.cmd -Value $cmd
$action = New-ScheduledTaskAction -Execute 'cmd.exe' -Argument '/c C:\\vb\\jobs\\{name}.cmd'
$principal = {principal}
# Priority 4: normal. The default (7) runs the task below normal, and
# Chromium's test launchers refuse to run in such a process.
$settings = New-ScheduledTaskSettingsSet -ExecutionTimeLimit (New-TimeSpan -Hours 12) `
  -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -Priority 4
Register-ScheduledTask -TaskName 'vb-{name}' -Action $action -Principal $principal `
  -Settings $settings -Force | Out-Null
Start-ScheduledTask -TaskName 'vb-{name}'
Write-Output 'started vb-{name}'
"""


def winrm(script: str, capture: bool = False) -> subprocess.CompletedProcess:
    return subprocess.run(["docker", "exec", CONTAINER, "python3", "/opt/vbvm/winrm_run.py",
                           script], text=True, capture_output=capture)


def cmd_job(args: argparse.Namespace) -> int:
    if not JOB_NAME.match(args.name):
        raise VmError("a job name is 1 to 40 lowercase letters, digits and dashes")
    target = root() / "exchange" / "_jobs" / f"{args.name}.ps1"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(Path(args.file).read_text(encoding="utf-8"), encoding="utf-8-sig")
    (root() / "exchange" / "_logs" / f"{args.name}.log").unlink(missing_ok=True)
    return winrm(job_launcher(args.name, args.interactive,
                              getattr(args, "elevated", True))).returncode


def cmd_job_wait(args: argparse.Namespace) -> int:
    if not JOB_NAME.match(args.name):
        raise VmError("a job name is 1 to 40 lowercase letters, digits and dashes")
    started = time.monotonic()
    probe = (f"if (Test-Path C:\\vb\\logs\\{args.name}.exit) "
             f"{{ 'exit ' + (Get-Content C:\\vb\\logs\\{args.name}.exit).Trim() }} "
             f"else {{ 'running' }}")
    while time.monotonic() - started < args.timeout:
        result = winrm(probe, capture=True)
        line = result.stdout.strip()
        if result.returncode == 0 and line.startswith("exit "):
            code = int(line.split()[1])
            log = root() / "exchange" / "_logs" / f"{args.name}.log"
            if log.exists():
                tail = log.read_text(encoding="utf-8", errors="replace").splitlines()[-40:]
                print("\n".join(tail))
            print(f"job {args.name}: exit {code} after {time.monotonic() - started:.0f} s"
                  f" of waiting; log {log}")
            return code
        time.sleep(30)
    print(f"job {args.name}: still running after {args.timeout} s", file=sys.stderr)
    return 124


VSWHERE_CALL = r'r"\vswhere.exe -prerelease"'


def packaging_script(text: str) -> str:
    """depot_tools' package_from_installed.py, finding Build Tools too.

    Its vswhere call lists Visual Studio products only; Build Tools is a
    product of its own, which "-products *" includes.
    """
    if text.count(VSWHERE_CALL) != 1:
        raise VmError("package_from_installed.py changed: its vswhere call is not where expected")
    return text.replace(VSWHERE_CALL, r'r"\vswhere.exe -products * -prerelease"')


def chromium_root() -> Path:
    return Path(os.environ.get("VB_CHROMIUM_ROOT", Path.home() / "vb-chromium"))


# build/vs_toolchain.py's TOOLCHAIN_HASH: the toolchain this Chromium version
# names, which GYP_MSVS_HASH_<it> maps to ours.
CANONICAL_HASH = re.compile(r"^TOOLCHAIN_HASH = '([0-9a-f]+)'$", re.MULTILINE)
ZIP_NAME = re.compile(r"^[0-9a-f]{10}\.zip$")


def toolchain_env(canonical: str, ours: str) -> str:
    return ("# Written by fork/scripts/winvm.py toolchain-install; read by build.py.\n"
            "DEPOT_TOOLS_WIN_TOOLCHAIN_BASE_URL=/chromium/win-toolchain\n"
            f"GYP_MSVS_HASH_{canonical}={ours}\n")


def cmd_toolchain_install(args: argparse.Namespace) -> int:
    source = root() / "exchange" / "_toolchain"
    zips = [p for p in source.glob("*.zip") if ZIP_NAME.match(p.name)]
    if len(zips) != 1:
        raise VmError(f"expected one packaged toolchain zip in {source}, found {len(zips)}")
    package = zips[0]
    expected = (source / (package.name + ".sha256")).read_text().split()[0]
    digest = hashlib.sha256()
    with package.open("rb") as f:
        for block in iter(lambda: f.read(1 << 22), b""):
            digest.update(block)
    if digest.hexdigest() != expected:
        raise VmError(f"{package.name}: SHA-256 differs from the one the guest wrote")
    vs_toolchain = (chromium_root() / "src" / "build" / "vs_toolchain.py").read_text()
    match = CANONICAL_HASH.search(vs_toolchain)
    if not match:
        raise VmError("TOOLCHAIN_HASH not found in build/vs_toolchain.py")
    target = chromium_root() / "win-toolchain"
    target.mkdir(exist_ok=True)
    os.replace(package, target / package.name)
    os.replace(source / (package.name + ".sha256"), target / (package.name + ".sha256"))
    env = toolchain_env(match.group(1), package.stem)
    (target / "env").write_text(env)
    print(f"{target / package.name}: SHA-256 checked; env file written")
    env_args = []
    for line in env.splitlines():
        if line and not line.startswith("#"):
            env_args += ["--env", line]
    started = time.monotonic()
    code = subprocess.run([sys.executable, str(REPO / "fork" / "scripts" / "build_env.py"), "run",
                           "--fuse", "--network", "none", *env_args, "--",
                           "python3", "build/vs_toolchain.py", "update", "--force"]).returncode
    print(f"vs_toolchain.py update: exit {code}, {time.monotonic() - started:.0f} s")
    return code


def runtime_files(out_dir: Path, deps: list[str]) -> list[tuple[Path, str]]:
    """(host path, archive name) for each runtime file under src/.

    gn lists the files relative to the output folder: the build's own files,
    and ../../ for the source tree. Folders end with a slash and are taken
    whole.
    """
    src = out_dir.parents[1]
    files: dict[str, Path] = {}
    for entry in deps:
        entry = entry.strip()
        if not entry:
            continue
        # Lexically, not through symbolic links: src/vietbrowser is a link to
        # the overlay (fork/src/vietbrowser), and its files keep their place
        # under src/ in the guest.
        path = Path(os.path.normpath(out_dir / entry))
        if Path(os.path.normpath(src)) not in path.parents:
            raise VmError(f"runtime file outside the checkout: {entry}")
        found = [f for f in path.rglob("*") if f.is_file()] if path.is_dir() else [path]
        for f in found:
            if not f.is_file():
                raise VmError(f"runtime file missing (build first?): {entry}")
            files["src/" + f.relative_to(os.path.normpath(src)).as_posix()] = f
    return sorted(((path, name) for name, path in files.items()), key=lambda item: item[1])


def cmd_stage_build(args: argparse.Namespace) -> int:
    sys.path.insert(0, str(REPO / "fork" / "scripts"))
    import build  # noqa: PLC0415 (only this command needs the build helpers)
    import tarfile  # noqa: PLC0415

    chromium = chromium_root()
    out_dir = chromium / "src" / "out" / args.config
    lists = out_dir / "vietbrowser_runtime_deps"
    lists.mkdir(exist_ok=True)
    options, prefix = build.windows_options(chromium)
    script = "export PATH=/chromium/depot_tools:$PATH; " + "; ".join(
        f"gn desc out/{args.config} '{target}' runtime_deps "
        f"> out/{args.config}/vietbrowser_runtime_deps/{i}.txt || exit 1"
        for i, target in enumerate(args.targets))
    if build.run_in_container([*prefix, "bash", "-c", script],
                              options=["--network", "none", *options]) != 0:
        raise VmError("gn desc failed")
    deps: list[str] = []
    for i in range(len(args.targets)):
        deps += (lists / f"{i}.txt").read_text().splitlines()
    deps += args.extra
    files = runtime_files(out_dir, deps)
    target = root() / "exchange" / "_builds" / f"{args.config}.tar"
    target.parent.mkdir(parents=True, exist_ok=True)
    partial = target.with_name(target.name + ".part")
    started = time.monotonic()
    with tarfile.open(partial, "w") as tar:
        for path, name in files:
            tar.add(path, arcname=name, recursive=False)
    os.replace(partial, target)
    size = target.stat().st_size / 1e9
    print(f"{target}: {len(files)} files, {size:.2f} GB, {time.monotonic() - started:.0f} s")
    return 0


GTEST_SCRIPT = """$ErrorActionPreference = 'Stop'
$out = 'C:\\vb\\src\\out\\{config}'
$summary = 'C:\\vb\\logs\\{name}.json'
Remove-Item -ErrorAction SilentlyContinue $summary
Set-Location $out
$started = Get-Date
# The launcher writes to its error stream; that is not a failure of this script.
$ErrorActionPreference = 'Continue'
& .\\{binary} --test-launcher-summary-output=$summary --test-launcher-retry-limit=0 `
  --test-launcher-jobs={jobs} {filter}
$code = $LASTEXITCODE
Write-Output "{binary}: exit $code, $([math]::Round(((Get-Date) - $started).TotalSeconds)) s"
if (Test-Path $summary) {{
  curl.exe -fsS -T $summary http://10.0.2.2:8080/_results/{name}.json
}} else {{
  Write-Output 'no summary was written'
}}
exit $code
"""


def gtest_script(name: str, config: str, binary: str, jobs: int, gtest_filter: str) -> str:
    if not re.match(r"^[A-Za-z0-9_]+\.exe$", binary):
        raise VmError(f"not a test binary name: {binary}")
    if gtest_filter and not re.match(r"^[A-Za-z0-9_.*:/\-]+$", gtest_filter):
        raise VmError(f"unexpected characters in the filter: {gtest_filter}")
    return GTEST_SCRIPT.format(name=name, config=config, binary=binary, jobs=jobs,
                               filter=f"--gtest_filter={gtest_filter}" if gtest_filter else "")


def cmd_gtest(args: argparse.Namespace) -> int:
    if not JOB_NAME.match(args.name):
        raise VmError("a job name is 1 to 40 lowercase letters, digits and dashes")
    script = root() / "exchange" / "_jobs" / f"{args.name}.gtest.ps1"
    script.parent.mkdir(parents=True, exist_ok=True)
    script.write_text(gtest_script(args.name, args.config, args.binary, args.jobs, args.filter))
    (root() / "exchange" / "_results" / f"{args.name}.json").unlink(missing_ok=True)
    args.file = str(script)
    return cmd_job(args)


def cmd_smoke(args: argparse.Namespace) -> int:
    sys.path.insert(0, str(REPO / "fork" / "scripts"))
    import smoke_test  # noqa: PLC0415

    folder = root() / "exchange" / "_smoke"
    shutil.rmtree(folder, ignore_errors=True)
    (folder / "cert").mkdir(parents=True)
    shutil.copy(REPO / "fork" / "scripts" / "smoke_test.py", folder)
    smoke_test.make_certificate(folder / "cert")
    (root() / "exchange" / "_results" / "smoke-windows.json").unlink(missing_ok=True)
    args.name, args.interactive = "smoke", True
    args.file = str(TOOLS / "guest" / "smoke-test.ps1")
    return cmd_job(args)


def stage_program_name(previous: Path, folder: Path) -> list[str]:
    """Puts the files of the program-name check in `folder` (exchange/_program)."""
    if not previous.is_file():
        raise VmError(f"no installer at {previous}")
    shutil.rmtree(folder, ignore_errors=True)
    (folder / "previous").mkdir(parents=True)
    shutil.copy(previous, folder / "previous" / "mini_installer.exe")
    shutil.copy(REPO / "fork" / "scripts" / "profile_carryover_check.py", folder)
    shutil.copy(TOOLS / "guest" / "fill-folder-dialog.ps1", folder)
    return sorted(str(path.relative_to(folder)) for path in folder.rglob("*") if path.is_file())


def cmd_program_name(args: argparse.Namespace) -> int:
    """The program-name check (rebrand-addresses-and-program-name task 4.4)."""
    staged = stage_program_name(Path(args.previous), root() / "exchange" / "_program")
    print("staged: " + ", ".join(staged))
    (root() / "exchange" / "_results" / "program-name-windows.json").unlink(missing_ok=True)
    # As a user's own session: without administrator rights.
    args.name, args.interactive, args.elevated = "program-name", True, False
    args.file = str(TOOLS / "guest" / "program-name-check.ps1")
    return cmd_job(args)


def cmd_toolchain_scripts(args: argparse.Namespace) -> int:
    chromium = chromium_root()
    source = chromium / "src" / "third_party" / "depot_tools" / "win_toolchain"
    target = root() / "exchange" / "_toolchain"
    target.mkdir(parents=True, exist_ok=True)
    (target / "package_from_installed.py").write_text(
        packaging_script((source / "package_from_installed.py").read_text(encoding="utf-8")),
        encoding="utf-8")
    shutil.copy(source / "get_toolchain_if_necessary.py", target)
    print(f"{target}: package_from_installed.py (vswhere -products *), "
          "get_toolchain_if_necessary.py")
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="action", required=True)
    sub.add_parser("image")
    install = sub.add_parser("install")
    install.add_argument("--iso", required=True)
    install.add_argument("--disk-size", default="160G")
    install.add_argument("--force", action="store_true")
    for p in (install, sub.add_parser("start")):
        p.add_argument("--cpus", type=int, default=8)
        p.add_argument("--memory", default="16G")
    stop = sub.add_parser("stop")
    stop.add_argument("--timeout", type=int, default=300)
    sub.add_parser("status")
    wait = sub.add_parser("wait")
    wait.add_argument("--timeout", type=int, default=3600)
    shot = sub.add_parser("screenshot")
    shot.add_argument("out")
    ps = sub.add_parser("ps")
    ps.add_argument("--file")
    ps.add_argument("script", nargs=argparse.REMAINDER)
    job = sub.add_parser("job")
    job.add_argument("name")
    job.add_argument("--file", required=True)
    job.add_argument("--interactive", action="store_true")
    job_wait = sub.add_parser("job-wait")
    job_wait.add_argument("name")
    job_wait.add_argument("--timeout", type=int, default=3600)
    sub.add_parser("toolchain-scripts")
    sub.add_parser("toolchain-install")
    stage = sub.add_parser("stage-build")
    stage.add_argument("config")
    stage.add_argument("targets", nargs="+")
    stage.add_argument("--extra", action="append", default=[],
                       help="another file, relative to the output folder")
    sub.add_parser("smoke")
    program_name = sub.add_parser("program-name")
    program_name.add_argument("--previous", required=True,
                              help="the installer of a build from before the rename")
    gtest = sub.add_parser("gtest")
    gtest.add_argument("name")
    gtest.add_argument("binary")
    gtest.add_argument("--config", default="win-dev")
    gtest.add_argument("--interactive", action="store_true")
    gtest.add_argument("--filter", default="")
    gtest.add_argument("--jobs", type=int, default=1)
    args = parser.parse_args(argv)

    handlers = {"image": lambda a: (print(build_image()), 0)[1], "install": cmd_install,
                "start": cmd_start, "stop": cmd_stop, "status": cmd_status,
                "wait": cmd_wait, "screenshot": cmd_screenshot, "ps": cmd_ps,
                "job": cmd_job, "job-wait": cmd_job_wait,
                "toolchain-scripts": cmd_toolchain_scripts,
                "toolchain-install": cmd_toolchain_install,
                "stage-build": cmd_stage_build, "gtest": cmd_gtest, "smoke": cmd_smoke,
                "program-name": cmd_program_name}
    try:
        return handlers[args.action](args)
    except (VmError, subprocess.CalledProcessError) as error:
        print(f"winvm.py: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
