#!/usr/bin/env python3
"""The AI agent's connector opens no network socket (add-ai-agent task 1.3,
design D3; spec ai-agent, "A connector for MCP clients" and "No new internet
connection").

Runs the built connector vietbrowser-agent-mcp under strace, as an MCP client
starts it, and lists every socket it creates:

  1. with no browser running: it must answer MCP's initialize with the error
     "VietBrowser is not running" and create no socket other than AF_UNIX;
  2. with the built browser running (headless, a new profile whose setting
     "Claude điều khiển trình duyệt" is on): it must reach the browser
     through the local channel, get answers to initialize and tools/list, and
     create no socket other than AF_UNIX.

The browser's question to the user is left unanswered: tools/list is
answered before the user allows a session (design D5).

With --docker IMAGE it checks the desktop image instead (task 6.3; the help
page's command): it starts a container of IMAGE whose profile has the setting
on, waits for the channel, and runs the connector as Claude Code would,
through "docker exec -i <container> /opt/vietbrowser/vietbrowser-agent-mcp".
It must answer initialize and list the tools. The container is stopped and
removed at the end.

Usage:
  agent_connector_check.py [--out DIR]   (default: ~/vb-chromium/src/out/linux-dev)
  agent_connector_check.py --docker IMAGE
Exit status: 0 when the runs pass, 1 when one fails, 2 when it could not run.
Linux only; needs strace (or Docker for --docker).
"""

from __future__ import annotations

import argparse
import json
import os
import re
import selectors
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

INITIALIZE = {"jsonrpc": "2.0", "id": 1, "method": "initialize",
              "params": {"protocolVersion": "2025-06-18", "capabilities": {},
                         "clientInfo": {"name": "agent-connector-check", "version": "1"}}}
INITIALIZED = {"jsonrpc": "2.0", "method": "notifications/initialized"}
TOOLS_LIST = {"jsonrpc": "2.0", "id": 2, "method": "tools/list"}

SOCKET_CALL = re.compile(r"\bsocket\((AF_\w+|PF_\w+|\d+)")


class CheckError(Exception):
    pass


def socket_families(strace_log: str) -> list[str]:
    """The address families of the socket() calls in an strace log."""
    return SOCKET_CALL.findall(strace_log)


def network_families(families: list[str]) -> list[str]:
    """The families that are not local (AF_UNIX / AF_LOCAL)."""
    return [f for f in families if f not in ("AF_UNIX", "AF_LOCAL", "PF_UNIX", "PF_LOCAL")]


def run_connector(connector: Path, user_data_dir: Path, messages: list[dict],
                  wait: float) -> tuple[list[dict], list[str]]:
    """Runs the connector under strace, sends `messages` and keeps its input
    open, as an MCP client does, until it has answered every request or
    `wait` seconds passed. Returns the answers and the families of the
    sockets it created."""
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "strace.log"
        answers = talk(["strace", "-f", "-qq", "-e", "trace=socket,connect", "-o", str(log),
                        str(connector), f"--user-data-dir={user_data_dir}"], messages, wait)
        return answers, socket_families(log.read_text())


def talk(command: list[str], messages: list[dict], wait: float) -> list[dict]:
    """Starts `command` as an MCP client starts a server, sends `messages`
    and keeps its input open until every request is answered or `wait`
    seconds passed; then closes its input and waits for it to end. Returns
    the answers."""
    expected = sum(1 for m in messages if "id" in m)
    process = subprocess.Popen(
        command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL)
    process.stdin.write("".join(json.dumps(m) + "\n" for m in messages).encode())
    process.stdin.flush()
    answers: list[dict] = []
    buffer = b""
    end = time.time() + wait
    with selectors.DefaultSelector() as selector:
        selector.register(process.stdout, selectors.EVENT_READ)
        while len(answers) < expected and time.time() < end:
            if not selector.select(timeout=max(0.0, end - time.time())):
                break
            chunk = os.read(process.stdout.fileno(), 65536)
            if not chunk:
                break
            buffer += chunk
            while b"\n" in buffer:
                line, buffer = buffer.split(b"\n", 1)
                if line.strip():
                    answers.append(json.loads(line))
    # The client goes away: the connector ends.
    process.stdin.close()
    try:
        process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
    process.stdout.close()
    return answers


def start_browser(chrome: Path, user_data_dir: Path) -> subprocess.Popen:
    profile = user_data_dir / "Default"
    profile.mkdir(parents=True)
    (profile / "Preferences").write_text(json.dumps(
        {"vietbrowser": {"ai_agent": {"enabled": True}}}))
    return subprocess.Popen(
        [str(chrome), "--ozone-platform=headless", f"--user-data-dir={user_data_dir}",
         "--no-first-run", "--no-default-browser-check", "--disable-gpu", "about:blank"],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def check(out: Path) -> list[str]:
    """Both runs; returns the problems found."""
    connector = out / "vietbrowser-agent-mcp"
    chrome = out / "vietbrowser"
    for needed in (connector, chrome):
        if not needed.is_file():
            raise CheckError(f"no {needed}: build chrome first")
    if not shutil.which("strace"):
        raise CheckError("strace is not installed")
    problems = []
    with tempfile.TemporaryDirectory() as tmp:
        # 1. No browser.
        answers, families = run_connector(connector, Path(tmp) / "none", [INITIALIZE], 20)
        message = answers[0].get("error", {}).get("message", "") if answers else ""
        print(f"no browser: sockets {families or 'none'}; answer: {message[:70]}")
        if "not running" not in message:
            problems.append(f"no browser: unexpected answer {answers}")
        if network_families(families):
            problems.append(f"no browser: network sockets {network_families(families)}")

        # 2. The browser with the setting on.
        user_data_dir = Path(tmp) / "browser"
        browser = start_browser(chrome, user_data_dir)
        try:
            link = user_data_dir / "AgentSocket"
            end = time.time() + 60
            while not link.is_symlink() and time.time() < end:
                time.sleep(0.2)
            if not link.is_symlink():
                problems.append("browser: no AgentSocket link after 60 s")
                return problems
            socket_dir = Path(os.readlink(link)).parent
            answers, families = run_connector(
                connector, user_data_dir, [INITIALIZE, INITIALIZED, TOOLS_LIST], 8)
        finally:
            browser.terminate()
            try:
                browser.wait(timeout=20)
            except subprocess.TimeoutExpired:
                browser.kill()
            # SIGTERM takes Chromium's fast exit, which leaves the socket's
            # private directory; the browser would remove it at its next
            # start with this profile, which does not come.
            if link.is_symlink() and socket_dir.name.startswith("vietbrowser-agent."):
                shutil.rmtree(socket_dir, ignore_errors=True)
        by_id = {a.get("id"): a for a in answers}
        server = by_id.get(1, {}).get("result", {}).get("serverInfo", {}).get("name")
        tools = [t["name"] for t in by_id.get(2, {}).get("result", {}).get("tools", [])]
        print(f"browser: sockets {families}; server {server}; {len(tools)} tools: "
              f"{', '.join(tools)}")
        if server != "vietbrowser":
            problems.append(f"browser: initialize not answered: {answers}")
        if len(tools) != 15:
            problems.append(f"browser: tools/list gave {len(tools)} tools")
        if "AF_UNIX" not in families:
            problems.append("browser: the connector did not use the local socket")
        if network_families(families):
            problems.append(f"browser: network sockets {network_families(families)}")
    return problems


DOCKER_PROFILE = "/home/vietbrowser/.config/vietbrowser-dev"


def check_docker(image: str) -> list[str]:
    """The desktop image: the connector through docker exec -i."""
    if not shutil.which("docker"):
        raise CheckError("docker is not installed")
    name = f"vb-agent-check-{os.getpid()}"
    # The profile, with the setting on and past its first run, made before
    # the image's own start script starts the browser.
    prepare = (f"mkdir -p {DOCKER_PROFILE}/Default && "
               f"echo '{json.dumps({'vietbrowser': {'ai_agent': {'enabled': True}}})}' "
               f"> {DOCKER_PROFILE}/Default/Preferences && "
               f"touch '{DOCKER_PROFILE}/First Run' && "
               "exec /usr/local/bin/start-vietbrowser")
    subprocess.run(["docker", "run", "-d", "--rm", "--name", name, "--shm-size", "2g",
                    "--security-opt", "seccomp=unconfined", "--entrypoint", "/usr/bin/tini",
                    image, "--", "sh", "-c", prepare],
                   check=True, stdout=subprocess.DEVNULL)
    problems = []
    try:
        end = time.time() + 90
        while time.time() < end:
            if subprocess.run(["docker", "exec", name, "test", "-L",
                               f"{DOCKER_PROFILE}/AgentSocket"]).returncode == 0:
                break
            time.sleep(1)
        else:
            return ["docker: no AgentSocket link after 90 s"]
        started = time.time()
        answers = talk(["docker", "exec", "-i", name, "/opt/vietbrowser/vietbrowser-agent-mcp"],
                       [INITIALIZE, INITIALIZED, TOOLS_LIST], 20)
        by_id = {a.get("id"): a for a in answers}
        server = by_id.get(1, {}).get("result", {}).get("serverInfo", {})
        tools = [t["name"] for t in by_id.get(2, {}).get("result", {}).get("tools", [])]
        print(f"docker exec: server {server.get('name')} {server.get('version')}; "
              f"{len(tools)} tools; {time.time() - started:.1f} s")
        if server.get("name") != "vietbrowser":
            problems.append(f"docker: initialize not answered: {answers}")
        if len(tools) != 15:
            problems.append(f"docker: tools/list gave {len(tools)} tools")
    finally:
        subprocess.run(["docker", "stop", "-t", "5", name],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return problems


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    root = Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser()
    parser.add_argument("--out", type=Path, default=root / "src" / "out" / "linux-dev")
    parser.add_argument("--docker", metavar="IMAGE",
                        help="check the desktop image's connector through docker exec")
    args = parser.parse_args(argv)
    try:
        problems = check_docker(args.docker) if args.docker else check(args.out)
    except (CheckError, OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"agent_connector_check.py: {error}", file=sys.stderr)
        return 2
    for problem in problems:
        print(f"FAIL  {problem}")
    print("PASS" if not problems else "FAIL")
    return 0 if not problems else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
