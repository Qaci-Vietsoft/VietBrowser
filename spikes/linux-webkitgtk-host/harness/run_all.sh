#!/usr/bin/env bash
# Builds the spike and runs the Linux feasibility gates in order, inside the dev container.
# From the worktree root on the host:
#   cargo xtask devenv run bash spikes/linux-webkitgtk-host/harness/env.sh bash harness/run_all.sh [steps...]
# Without arguments: build, then L1-L11 and L14, plus the API version table.
# L12 (performance, about 5 minutes) and L13 (loads accounts.google.com once) run only when named.
# Full output of each step goes to runs/<step>.out; each gate writes its evidence to
# docs/architecture/feasibility/<gate>/result.json. A gate's process exits 0 even when a check
# fails: read "all_checks_passed" and the FAIL lines.
set -uo pipefail
cd "$(dirname "$0")/.."
mkdir -p runs
steps=("$@")
if [ ${#steps[@]} -eq 0 ]; then
  steps=(build L1 L2 L3 L4 L5 L6 L7 L8 L9 L10 L11 L14 api)
fi
status=0
for step in "${steps[@]}"; do
  out="runs/$step.out"
  start=$(date +%s)
  case "$step" in
    build) bash harness/build.sh > "$out" 2>&1 ;;
    api) python3 harness/api_versions.py > "$out" 2>&1 ;;
    L*) python3 "harness/gate_$(echo "$step" | tr 'L' 'l').py" > "$out" 2>&1 ;;
    *) echo "unknown step $step" > "$out"; false ;;
  esac
  rc=$?
  [ $rc -eq 0 ] || status=1
  grep -q 'all_checks_passed = False\|^Traceback' "$out" && status=1
  echo "=== $step exit=$rc $(( $(date +%s) - start ))s"
  grep -E '^(FAIL|L[0-9]+ all_checks|Traceback)' "$out" | cut -c1-400
done
exit $status
