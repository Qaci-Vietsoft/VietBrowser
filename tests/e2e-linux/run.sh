#!/usr/bin/env bash
# L4-linux suite: the built application under Xvfb (design D12, D15). `cargo xtask test --level
# l4-linux` runs this inside the dev container and records the report it writes:
#
#   cargo xtask devenv run cargo xtask test --level l4-linux
#
# Directly (inside the dev container), with runner options such as `-k test_smoke` or `--repeat 5`:
#
#   cargo xtask devenv run bash tests/e2e-linux/run.sh -k test_smoke
#
# Steps: build the UI bundle, the `e2e` test build (debug, feature `e2e`) and the release build
# (feature `shell` only), copy both binaries aside, then run tests/e2e-linux/runner.py. When a
# build fails, the runner still runs with `--blocked`, so every test is recorded as skipped.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"
TARGET="${CARGO_TARGET_DIR:-$ROOT/target}"
RUN_DIR="$(mktemp -d /tmp/vb-l4-XXXXXX)"
REPORT="${VB_L4_REPORT:-$RUN_DIR/report.json}"
export VB_L4_RUN_DIR="$RUN_DIR"
mkdir -p "$RUN_DIR/bin"
blocked=""

run() {
  echo "run.sh: \$ $*" >&2
  "$@"
}

if [ ! -d ui/node_modules ]; then
  run npm --prefix ui ci --no-audit --no-fund || blocked="npm ci failed"
fi
if [ -z "$blocked" ]; then
  run npm --prefix ui run build || blocked="UI build failed"
fi
if [ -z "$blocked" ]; then
  if run cargo build -p vb-app --features e2e --locked; then
    cp "$TARGET/debug/vietbrowser" "$RUN_DIR/bin/vietbrowser-e2e" && export VB_L4_BIN_E2E="$RUN_DIR/bin/vietbrowser-e2e"
  else
    blocked="e2e build failed"
  fi
fi
if [ -z "$blocked" ]; then
  if run cargo build -p vb-app --features shell --release --locked; then
    cp "$TARGET/release/vietbrowser" "$RUN_DIR/bin/vietbrowser-release" && export VB_L4_BIN_RELEASE="$RUN_DIR/bin/vietbrowser-release"
  else
    blocked="release build failed"
  fi
fi

if [ -n "$blocked" ]; then
  run python3 tests/e2e-linux/runner.py --report "$REPORT" --blocked "$blocked" "$@"
else
  run python3 tests/e2e-linux/runner.py --report "$REPORT" "$@"
fi
status=$?
echo "run.sh: report $REPORT; session files in $RUN_DIR" >&2
exit $status
