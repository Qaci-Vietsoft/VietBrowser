#!/usr/bin/env bash
# Runs a command inside the dev container with the spike's own target directory.
#
# From the worktree root on the host:
#   cargo xtask devenv run bash spikes/linux-webkitgtk-host/harness/env.sh <command> [args...]
#
# The dev container sets CARGO_TARGET_DIR to the checkout's shared target volume; the spike is
# outside the workspace and keeps its build output in its own (gitignored) target/ directory.
set -euo pipefail
SPIKE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export CARGO_TARGET_DIR="$SPIKE_DIR/target"
cd "$SPIKE_DIR"
exec "$@"
