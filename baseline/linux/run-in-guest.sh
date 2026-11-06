#!/usr/bin/env bash
# Run the benchmark inside the Linux baseline guest, configured the way a
# careful engineer would (config/protocol.json "linux-rt"). Run as root:
#
#   sudo bash baseline/linux/run-in-guest.sh dev 200 42
#   sudo bash baseline/linux/run-in-guest.sh final        # 10000 runs, holdout seed
#
# Status 2026-11-07: written, NOT YET RUN.
set -euo pipefail
cd "$(dirname "$0")/../.."

KIND="${1:-dev}"
RUNS="${2:-200}"
SEED="${3:-42}"
if [[ "$KIND" == final ]]; then
  RUNS=10000
  SEED=20261215
fi

uname -a | grep -q PREEMPT_RT || { echo "not running the PREEMPT_RT kernel"; exit 1; }
[[ $(id -u) -eq 0 ]] || { echo "run as root (SCHED_FIFO, cgroups, oom_score_adj)"; exit 1; }

# cgroup v2 group for the infotainment role
CG=/sys/fs/cgroup/rguard/ivi
mkdir -p "$CG"
echo "+memory +cpu" > /sys/fs/cgroup/rguard/cgroup.subtree_control 2>/dev/null || true
echo "+memory +cpu" > /sys/fs/cgroup/cgroup.subtree_control 2>/dev/null || true
echo 1024M > "$CG/memory.max"
echo 0 > "$CG/memory.swap.max" 2>/dev/null || true
echo "100000 100000" > "$CG/cpu.max"          # one CPU worth for SCHED_OTHER work
ulimit -c 0

make clean >/dev/null && make && make test

mkdir -p results
OUT="results/linux-rt-${KIND}-seed${SEED}.json"
RG_IVI_CGROUP="$CG" RG_OOM_PROTECT=1 \
  build/host/rguard bench --scenario all --runs "$RUNS" --seed "$SEED" \
  --mem-cap-mb 0 --label linux-rt-qemu --out "$OUT"

{
  echo "kernel: $(uname -r)"
  echo "sched_rt_runtime_us: $(cat /proc/sys/kernel/sched_rt_runtime_us)"
  echo "cgroup ivi: memory.max=$(cat $CG/memory.max) cpu.max=$(cat $CG/cpu.max)"
} > "${OUT%.json}.env.txt"

python3 tools/check_results.py "$OUT"
python3 tools/check_results.py --stop-loss "$OUT" || true
echo "wrote $OUT"
