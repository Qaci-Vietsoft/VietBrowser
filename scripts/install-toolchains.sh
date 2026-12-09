#!/usr/bin/env bash
# Installs the pinned user-level toolchains (no sudo): Rust (rust-toolchain.toml), the pinned
# nightly used only for fuzzing, and pinned cargo tools. Checks the Node.js version against .nvmrc.
# Idempotent: already-installed pinned versions are skipped.  (design D13, task 0.3)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

NIGHTLY="nightly-2026-12-01"
CARGO_DENY="0.22.3"
CARGO_FUZZ="0.13.2"
TAURI_CLI="2.13.0"
TAURI_DRIVER="2.2.0"   # WebDriver bridge for L4-linux end-to-end tests (with webkit2gtk-driver)

if ! command -v rustup >/dev/null 2>&1; then
  curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal --default-toolchain none
fi
# shellcheck disable=SC1091
source "${CARGO_HOME:-$HOME/.cargo}/env"

STABLE="$(sed -n 's/^channel = "\(.*\)"/\1/p' "$ROOT/rust-toolchain.toml")"
rustup toolchain install "$STABLE" --profile minimal --component rustfmt,clippy
rustup toolchain install "$NIGHTLY" --profile minimal

install_tool() { # crate version binary-check-command...
  local crate=$1 version=$2; shift 2
  if "$@" 2>/dev/null | grep -q "$version"; then
    echo "install-toolchains: $crate $version already installed"
  else
    cargo +"$STABLE" install --locked "$crate@$version"
  fi
}
install_tool cargo-deny "$CARGO_DENY" cargo deny --version
install_tool cargo-fuzz "$CARGO_FUZZ" cargo fuzz --version
install_tool tauri-cli "$TAURI_CLI" cargo tauri --version
# tauri-driver has no --version flag; ask cargo which version it installed.
install_tool tauri-driver "$TAURI_DRIVER" sh -c "cargo +$STABLE install --list | grep '^tauri-driver v'"

WANT_NODE="$(cat "$ROOT/.nvmrc")"
HAVE_NODE="$(node --version 2>/dev/null || echo none)"
if [[ "$HAVE_NODE" != "v$WANT_NODE" ]]; then
  echo "install-toolchains: Node.js $HAVE_NODE found, v$WANT_NODE expected (.nvmrc). Install it (e.g. 'nvm install') and rerun." >&2
  exit 1
fi
echo "install-toolchains: rust $STABLE, $NIGHTLY, cargo-deny $CARGO_DENY, cargo-fuzz $CARGO_FUZZ, tauri-cli $TAURI_CLI, tauri-driver $TAURI_DRIVER, node v$WANT_NODE"
