#!/usr/bin/env bash
# Installs the Ubuntu 22.04 system packages VietBrowser needs (design D13).
# Idempotent: installs only what is missing and reports what it changed.
# Run as a normal user; it asks for sudo only when something must be installed.
#
#   scripts/setup-ubuntu.sh            install missing packages
#   scripts/setup-ubuntu.sh --check    report missing packages, change nothing (exit 1 if any)
set -euo pipefail

MODE="install"
[[ "${1:-}" == "--check" ]] && MODE="check"

# Tauri 2 prerequisites (https://v2.tauri.app/start/prerequisites/)
TAURI_PKGS=(libwebkit2gtk-4.1-dev build-essential curl wget file libxdo-dev libssl-dev
            libayatana-appindicator3-dev librsvg2-dev pkg-config)
# Headless testing, WebDriver, accessibility inspection, screenshots, test certificates
TEST_PKGS=(webkit2gtk-driver xvfb xauth dbus dbus-x11 at-spi2-core python3-gi gir1.2-atspi-2.0
           x11-utils imagemagick openssl sqlite3 iproute2 procps bubblewrap xdg-dbus-proxy)
# Manual Vietnamese IME procedures and the informational GNOME Web baseline (gate L12)
MANUAL_PKGS=(ibus ibus-unikey epiphany-browser)
# Base tooling
BASE_PKGS=(git ca-certificates libatomic1)  # libatomic1: runtime dependency of Node.js >= 26

PKGS=("${BASE_PKGS[@]}" "${TAURI_PKGS[@]}" "${TEST_PKGS[@]}" "${MANUAL_PKGS[@]}")

# Playwright browser dependencies (Chromium + WebKit), read from Playwright's own dry run
# so the list matches the pinned Playwright version in ui/package.json. The dry run simulates
# `apt-get install -s`, which needs the apt package lists; without them it fails, so the lists are
# refreshed (install mode) or the result is reported as unknown (check mode), never as "none missing".
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SUDO=""
if [[ "$(id -u)" -ne 0 ]]; then SUDO="sudo"; fi
PW_UNKNOWN=0
PW_PKGS=()
pw_dry_run() { "$ROOT/ui/node_modules/.bin/playwright" install-deps --dry-run chromium webkit 2>&1 || true; }
pw_failed() { grep -q "apt-get install -s" <<<"$1"; }
if [[ -x "$ROOT/ui/node_modules/.bin/playwright" ]]; then
  PW_OUT="$(pw_dry_run)"
  if pw_failed "$PW_OUT" && [[ "$MODE" == "install" ]]; then
    echo "setup-ubuntu: refreshing apt package lists for Playwright's dependency check"
    $SUDO apt-get update -qq
    PW_OUT="$(pw_dry_run)"
  fi
  if pw_failed "$PW_OUT"; then
    PW_UNKNOWN=1
    echo "setup-ubuntu: cannot determine Playwright browser dependencies (apt package lists unavailable; run 'sudo apt-get update')" >&2
  elif grep -q 'Missing system dependencies' <<<"$PW_OUT"; then
    # Playwright >= 1.6x lists missing packages, one per indented line.
    mapfile -t PW_PKGS < <(sed -n '/Missing system dependencies/,$p' <<<"$PW_OUT" | tail -n +2 \
      | sed -n 's/^[[:space:]]\{2,\}\([a-z0-9][a-z0-9.+-]*\)[[:space:]]*$/\1/p')
  elif grep -q -- '--no-install-recommends' <<<"$PW_OUT"; then
    # Older Playwright prints the apt-get command instead.
    PW_LINE="$(grep -o -- '--no-install-recommends.*' <<<"$PW_OUT" | head -1)"
    PW_LINE="${PW_LINE#--no-install-recommends }"; PW_LINE="${PW_LINE%\"}"
    read -r -a PW_PKGS <<<"$PW_LINE"
  fi
  PKGS+=("${PW_PKGS[@]}")
else
  echo "note: ui/node_modules not installed yet; Playwright browser dependencies are skipped (rerun after 'npm ci' in ui/)"
fi

if [[ -r /etc/os-release ]]; then
  # shellcheck disable=SC1091
  . /etc/os-release
  if [[ "${ID:-}" != "ubuntu" || "${VERSION_ID:-}" != "22.04" ]]; then
    echo "warning: tested on Ubuntu 22.04; this is ${PRETTY_NAME:-unknown}" >&2
  fi
fi

missing=()
for p in "${PKGS[@]}"; do
  if ! dpkg-query -W -f='${Status}' "$p" 2>/dev/null | grep -q "install ok installed"; then
    missing+=("$p")
  fi
done
# de-duplicate
mapfile -t missing < <(printf '%s\n' "${missing[@]}" | awk 'NF && !seen[$0]++')

if [[ ${#missing[@]} -eq 0 ]]; then
  if [[ "$PW_UNKNOWN" -eq 1 ]]; then
    echo "setup-ubuntu: all ${#PKGS[@]} listed packages present, but Playwright's dependencies are unknown"
    exit 1
  fi
  echo "setup-ubuntu: no changes (all ${#PKGS[@]} packages present)"
  exit 0
fi

echo "setup-ubuntu: missing ${#missing[@]} package(s): ${missing[*]}"
if [[ "$MODE" == "check" ]]; then
  exit 1
fi

export DEBIAN_FRONTEND=noninteractive
$SUDO apt-get update
$SUDO apt-get install -y --no-install-recommends "${missing[@]}"
echo "setup-ubuntu: installed ${#missing[@]} package(s): ${missing[*]}"
