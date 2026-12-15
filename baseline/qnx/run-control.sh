#!/usr/bin/env bash
# Control run E1 (2026-12-15): the native QNX build with ONE change, the
# frame pulse sent at priority 55 (the compositor's own priority) instead of
# camsim's 60. Everything else is the main run: same binary sources, same
# QEMU guest (4 vCPU, 2048 MB), same seed, same --mem-cap-mb 0.
#
# Question it answers: F3b passes on the native build because (a) the pulse
# carries priority 60 into the compositor, or (b) the compositor blocks in
# MsgReceive instead of polling shared memory every 2 ms?
#   E1 fails -> (a): the priority travelling with the frame is the cause.
#   E1 passes -> (b): blocking receive, not the pulse priority.
#
#   source ~/qnx800/qnxsdp-env.sh
#   bash tools/qnx_vm.sh run &
#   bash baseline/qnx/run-control.sh [PULSE_PRIO=55] [RUNS=200] [SEED=42]
set -euo pipefail
cd "$(dirname "$0")/../.."

PP="${1:-55}"; RUNS="${2:-200}"; SEED="${3:-42}"
SC=F3b_cpu_storm_hiprio
command -v qcc >/dev/null || { echo "source qnxsdp-env.sh first"; exit 1; }
V="bash tools/qnx_vm.sh"

make TARGET=qnx PLAT=qnx
T=$(mktemp -d)
cp build/qnx-qnx/rguard "$T/rguard-native"
$V put "$T/rguard-native"
rm -rf "$T"

LABEL="qnx-native-qemu-control-pulse${PP}"
OUT="results/${LABEL}-seed${SEED}"
mkdir -p results/evidence
# pidin while the storm is on, sampled at priority 62 on the target (a
# priority-57 storm would starve a normal-priority sampler): which priority
# does the compositor run at with the pulse at $PP?
T=$(mktemp -d)
cat > "$T/ctl_sample.sh" <<EOS
sleep 20
for k in 1 2 3; do
  echo "--- pidin sample \$k during $SC, RG_PULSE_PRIO=$PP, sampler at priority 62"
  pidin -F '%a %b %N %p %J %B' | grep -E 'pid|rguard'
  sleep 0.7
done
EOS
$V put "$T/ctl_sample.sh"
rm -rf "$T"
$V ssh "cd /data/rg && (on -p 62 sh /data/rg/ctl_sample.sh > /data/rg/$LABEL-pidin.txt 2>&1 &) ; \
    RG_PULSE_PRIO=$PP ./rguard-native bench --scenario $SC \
    --runs $RUNS --seed $SEED --mem-cap-mb 0 --label $LABEL --out /data/rg/$LABEL.json" \
    > "$OUT.log" 2>&1
$V get "/data/rg/$LABEL.json" "$OUT.json"
$V get "/data/rg/$LABEL-pidin.txt" "results/evidence/$LABEL-pidin-F3b.txt" || true
{
  echo "date_utc: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "control: E1, native build, RG_PULSE_PRIO=$PP (main run: unset = camsim's 60)"
  echo "qemu: -smp 4 -m 2048 -enable-kvm -cpu host (same as the main run)"
  echo "binary: make TARGET=qnx PLAT=qnx, commit $(git rev-parse --short HEAD) + working tree"
  echo "command: RG_PULSE_PRIO=$PP rguard-native bench --scenario $SC --runs $RUNS --seed $SEED --mem-cap-mb 0 --label $LABEL"
  echo "uname: $($V ssh 'uname -a')"
} > "$OUT.env.txt"
python3 tools/check_results.py "$OUT.json"
