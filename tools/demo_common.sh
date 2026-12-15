# Shared helpers for tools/demo_*.sh (sourced, not run).
# Every demo runs from the WSL host in the repo root, prints each command
# with a "$" prompt before running it, and saves the terminal text to
# results/demo/<name>.txt so the recording can be checked line by line.
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
V="bash tools/qnx_vm.sh"
mkdir -p results/demo
DEMO_PAUSE="${DEMO_PAUSE:-1}"          # seconds between steps, for the recording

say()  { printf '\n\033[1;36m# %s\033[0m\n' "$*"; sleep "$DEMO_PAUSE"; }
host() { printf '\033[1;32mhost$\033[0m %s\n' "$*"; bash -c "$*"; sleep "$DEMO_PAUSE"; }
qnx()  { printf '\033[1;33mqnx#\033[0m %s\n' "$*"; $V ssh "$*"; sleep "$DEMO_PAUSE"; }
# record NAME: from here on, copy everything printed to results/demo/NAME.txt
record() { exec > >(tee >(sed -r 's/\x1b\[[0-9;]*m//g' > "results/demo/$1.txt")) 2>&1; }
need_vm() { $V ssh true 2>/dev/null || { echo "QNX VM is not running: bash tools/demo_1_boot.sh first"; exit 1; }; }
# copy the current binaries and target helper scripts to /data/rg (quiet)
push_target() {
  local t; t=$(mktemp -d)
  cp build/qnx-qnx/rguard "$t/rguard-native"; cp build/qnx-posix/rguard "$t/rguard-posix"
  [ -f build/qnx-tools/ipc_demo ] && cp build/qnx-tools/ipc_demo "$t/"
  cp tools/qnx_target/*.sh "$t/"
  $V put "$t"/* >/dev/null; rm -rf "$t"
}
