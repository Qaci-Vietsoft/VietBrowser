#!/usr/bin/env bash
# Runs the L3-linux tests of the WebKitGTK adapter inside the dev container.
#
# From the worktree root on the host:
#
#   cargo xtask devenv run bash crates/vb-engine-webkitgtk/tests/support/devenv-l3.sh
#       -> `cargo xtask test --level l3-linux` (records .vb-results/l3-linux.json)
#   cargo xtask devenv run bash crates/vb-engine-webkitgtk/tests/support/devenv-l3.sh --direct [cargo test args]
#       -> `cargo test -p vb-engine-webkitgtk --features real-engine` under Xvfb and a D-Bus session,
#          for example `--direct --test conformance -- title_is_reported`
#
# Why: the container runs as a uid without a passwd entry, and dbus-daemon (started by
# dbus-run-session, which the l3-linux level uses) refuses to start without one. This script
# builds tests/support/passwd-shim.c and puts a `dbus-daemon` wrapper first in PATH that preloads
# it into the daemon only. It also gives the run a short XDG_RUNTIME_DIR (the container has none).
# Nothing here touches the engine's sandbox or the tests' own environment.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../../.." && pwd)"
WORK="$(mktemp -d /tmp/vb-l3env-XXXXXX)"
trap 'rm -rf "$WORK"' EXIT

gcc -shared -fPIC -O2 -o "$WORK/passwd-shim.so" "$HERE/passwd-shim.c" -ldl
mkdir -p "$WORK/bin" "$WORK/run"
chmod 700 "$WORK/run"
DAEMON="$(command -v dbus-daemon)"
# The daemon's standard output goes to standard error: services it activates (WebKit asks for the
# accessibility bus, whose registry prints a line on start) inherit it, and the l3-linux level
# reads test outcomes from the test binaries' standard output, line by line. dbus-run-session
# reads the bus address from its own pipe, not from standard output.
cat > "$WORK/bin/dbus-daemon" <<EOF
#!/bin/sh
LD_PRELOAD="$WORK/passwd-shim.so" exec "$DAEMON" "\$@" 1>&2
EOF
chmod +x "$WORK/bin/dbus-daemon"
export PATH="$WORK/bin:$PATH"
export XDG_RUNTIME_DIR="$WORK/run"

# The tests' `VB-L3:` measurement lines are collected here and printed after the run (under
# xvfb-run they cannot go to standard error during it: it is merged into standard output).
export VB_L3_REPORT="$WORK/l3-reports.log"

cd "$ROOT"
status=0
if [ "${1:-}" = "--direct" ]; then
  shift
  xvfb-run -a -s "-screen 0 1600x1000x24" dbus-run-session -- \
    cargo test -p vb-engine-webkitgtk --features real-engine "$@" || status=$?
else
  cargo xtask test --level l3-linux "$@" || status=$?
fi
if [ -s "$VB_L3_REPORT" ]; then
  echo "---- VB-L3 measurements ----" >&2
  cat "$VB_L3_REPORT" >&2
fi
exit "$status"
