#!/usr/bin/env bash
# Control runs E2 and E3 (2026-12-15), inside the Linux PREEMPT_RT guest, as
# root: the main Linux run with ONE change, the compositor (rvc) at a given
# SCHED_FIFO priority instead of 55. Same guest, same cgroup limits for ivi,
# same seed as run-in-guest.sh.
#   E2: rvc at 58, just above the misconfigured infotainment threads (57).
#   E3: rvc at 60, the priority the QNX native compositor actually runs at
#       while it handles a frame (results/evidence/qnx-native-pidin-F3b.txt).
#
# Question it answers: does the hand fix ("configure the compositor above
# every infotainment thread") really fix F3b on Linux?
#
#   sudo bash baseline/linux/run-control.sh [RVC_PRIO=58] [RUNS=200] [SEED=42]
#   sudo bash baseline/linux/run-control.sh 58 200 42    # E2
#   sudo bash baseline/linux/run-control.sh 60 200 42    # E3
set -euo pipefail
cd "$(dirname "$0")/../.."

RP="${1:-58}"; RUNS="${2:-200}"; SEED="${3:-42}"
SC=F3b_cpu_storm_hiprio
case "$RP" in
  58) EXP=E2 ;;
  60) EXP=E3 ;;
  *)  EXP="ad hoc" ;;
esac

uname -a | grep -q PREEMPT_RT || { echo "not running the PREEMPT_RT kernel"; exit 1; }
[[ $(id -u) -eq 0 ]] || { echo "run as root (SCHED_FIFO, cgroups, oom_score_adj)"; exit 1; }

# cgroup v2 group for the infotainment role: identical to run-in-guest.sh
CG=/sys/fs/cgroup/rguard/ivi
mkdir -p "$CG"
echo "+memory +cpu" > /sys/fs/cgroup/rguard/cgroup.subtree_control 2>/dev/null || true
echo "+memory +cpu" > /sys/fs/cgroup/cgroup.subtree_control 2>/dev/null || true
echo 1024M > "$CG/memory.max"
echo 0 > "$CG/memory.swap.max" 2>/dev/null || true
echo "100000 100000" > "$CG/cpu.max"
ulimit -c 0

make clean >/dev/null && make && make test

mkdir -p results
LABEL="linux-rt-qemu-control-rvc${RP}"
OUT="results/${LABEL}-seed${SEED}.json"
RG_RVC_PRIO="$RP" RG_IVI_CGROUP="$CG" RG_OOM_PROTECT=1 \
  build/host/rguard bench --scenario "$SC" --runs "$RUNS" --seed "$SEED" \
  --mem-cap-mb 0 --label "$LABEL" --out "$OUT" 2>&1 | tee "${OUT%.json}.log"

{
  echo "date_utc: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "control: $EXP, Linux PREEMPT_RT, RG_RVC_PRIO=$RP (main run: unset = 55)"
  echo "command: RG_RVC_PRIO=$RP RG_IVI_CGROUP=$CG RG_OOM_PROTECT=1 rguard bench --scenario $SC --runs $RUNS --seed $SEED --mem-cap-mb 0 --label $LABEL"
  echo "kernel: $(uname -r)"
  echo "sched_rt_runtime_us: $(cat /proc/sys/kernel/sched_rt_runtime_us)"
  echo "cgroup ivi: memory.max=$(cat $CG/memory.max) cpu.max=$(cat $CG/cpu.max)"
  echo "qemu: -smp 4 -m 2048 (baseline/linux/make-guest.sh), kvm=yes"
  echo "uname: $(uname -a)"
} > "${OUT%.json}.env.txt"

python3 tools/check_results.py "$OUT"
echo "wrote $OUT"
