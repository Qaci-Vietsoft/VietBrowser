#!/usr/bin/env bash
# Builds the three spike variants inside the dev container and records the build evidence.
#   target/debug/vb-spike-host          default build (gates L1-L10, L13, L14)
#   target/release/vb-spike-host        release build (L12 performance)
#   target/e2e/debug/vb-spike-host      `e2e` feature build (L11 WebDriver)
# Run from the worktree root on the host:
#   cargo xtask devenv run bash spikes/linux-webkitgtk-host/harness/env.sh bash harness/build.sh
set -euo pipefail
cd "$(dirname "$0")/.."
out=../../docs/architecture/feasibility/L1
mkdir -p "$out"
{
  echo "# spike build log ($(date -u +%Y-%m-%dT%H:%M:%SZ), dev container ubuntu:22.04)"
  echo "\$ rustc --version"; rustc --version
  echo "\$ cargo tauri --version"; cargo tauri --version
  echo "\$ pkg-config --modversion webkit2gtk-4.1 gtk+-3.0"; pkg-config --modversion webkit2gtk-4.1 gtk+-3.0
  echo "\$ cargo build --locked"
  cargo build --locked 2>&1 | grep -vE '^\s+Compiling ' | tail -n 15
  echo "\$ cargo build --locked --release"
  cargo build --locked --release 2>&1 | grep -vE '^\s+Compiling ' | tail -n 5
  echo "\$ cargo build --locked --features e2e --target-dir target/e2e"
  cargo build --locked --features e2e --target-dir target/e2e 2>&1 | grep -vE '^\s+Compiling ' | tail -n 5
  echo "\$ cargo tree --locked -e normal -i webkit2gtk --depth 2"
  cargo tree --locked -e normal -i webkit2gtk --depth 2
  echo "\$ grep -A1 -E '^name = \"(tauri|tauri-runtime-wry|wry|tao|webkit2gtk|webkit2gtk-sys|gtk|glib|javascriptcore-rs)\"' Cargo.lock"
  grep -A1 -E '^name = "(tauri|tauri-runtime-wry|wry|tao|webkit2gtk|webkit2gtk-sys|gtk|glib|javascriptcore-rs)"$' Cargo.lock | grep -v '^--'
  echo "\$ ls -l target/debug/vb-spike-host target/release/vb-spike-host target/e2e/debug/vb-spike-host"
  ls -l target/debug/vb-spike-host target/release/vb-spike-host target/e2e/debug/vb-spike-host | awk '{print $5, $9}'
} > "$out/build.log" 2>&1
cat "$out/build.log"
