#!/usr/bin/env bash
# Build both QNX binaries on the WSL host and run them on the QNX 8.0 QEMU
# target over ssh. Status 2026-11-07: written, NOT YET RUN (no SDP yet).
#
#   source ~/qnx800/qnxsdp-env.sh
#   bash baseline/qnx/run-on-target.sh <target-ip> dev 200 42
#   bash baseline/qnx/run-on-target.sh <target-ip> final
#
# The target IP comes from `mkqnximage --getip` (QNX quick start docs).
# QNX-VERIFY: root login over ssh and the writable directory (/tmp below)
# depend on the image options; adjust after the first boot.
set -euo pipefail
cd "$(dirname "$0")/../.."

IP="$1"; KIND="${2:-dev}"; RUNS="${3:-200}"; SEED="${4:-42}"
if [[ "$KIND" == final ]]; then RUNS=10000; SEED=20261215; fi
command -v qcc >/dev/null || { echo "source qnxsdp-env.sh first"; exit 1; }

make TARGET=qnx PLAT=posix
make TARGET=qnx PLAT=qnx
mkdir -p results
for P in posix qnx; do
  scp "build/qnx-$P/rguard" "root@$IP:/tmp/rguard-$P"
  LABEL=$([[ $P == posix ]] && echo qnx-portable-qemu || echo qnx-native-qemu)
  OUT="results/${LABEL}-${KIND}-seed${SEED}.json"
  ssh "root@$IP" "cd /tmp && ./rguard-$P bench --scenario all --runs $RUNS --seed $SEED \
      --mem-cap-mb 0 --label $LABEL --out /tmp/r.json; uname -a > /tmp/r.env.txt"
  scp "root@$IP:/tmp/r.json" "$OUT"
  scp "root@$IP:/tmp/r.env.txt" "${OUT%.json}.env.txt"
  python3 tools/check_results.py "$OUT"
done
