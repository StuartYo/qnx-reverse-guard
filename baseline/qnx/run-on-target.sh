#!/usr/bin/env bash
# Build both QNX binaries on the WSL host and run them on the QNX 8.0 QEMU
# target over ssh. Used for results/qnx-*-dev-seed42.json on 2026-12-15.
#
#   source ~/qnx800/qnxsdp-env.sh
#   bash tools/qnx_image/prepare.sh        # once: ssh key into the image
#   bash tools/qnx_vm.sh run &             # boots the VM (4 vCPU, 2048 MB)
#   bash baseline/qnx/run-on-target.sh dev 200 42
#   bash baseline/qnx/run-on-target.sh final
#
# VERIFIED 2026-12-15: root login over ssh works with the key that
# tools/qnx_image/prepare.sh puts into the image (port 2200 in the guest,
# 127.0.0.1:2240 on the host); /tmp is a link to /data/var/tmp and is
# writable; binaries live in /data/rg.
set -euo pipefail
cd "$(dirname "$0")/../.."

KIND="${1:-dev}"; RUNS="${2:-200}"; SEED="${3:-42}"
if [[ "$KIND" == final ]]; then RUNS=10000; SEED=20261215; fi
command -v qcc >/dev/null || { echo "source qnxsdp-env.sh first"; exit 1; }
V="bash tools/qnx_vm.sh"

make TARGET=qnx PLAT=posix
make TARGET=qnx PLAT=qnx
mkdir -p results
T=$(mktemp -d)
cp build/qnx-posix/rguard "$T/rguard-posix"
cp build/qnx-qnx/rguard "$T/rguard-native"
$V put "$T/rguard-posix" "$T/rguard-native"
rm -rf "$T"
for P in native posix; do
  LABEL=$([[ $P == posix ]] && echo qnx-portable-qemu || echo qnx-native-qemu)
  OUT="results/${LABEL}-${KIND}-seed${SEED}"
  $V ssh "cd /data/rg && ./rguard-$P bench --scenario all --runs $RUNS --seed $SEED \
      --mem-cap-mb 0 --label $LABEL --out /data/rg/$LABEL.json" > "$OUT.log" 2>&1
  $V get "/data/rg/$LABEL.json" "$OUT.json"
  $V ssh 'uname -a' > "$OUT.env.txt"
  python3 tools/check_results.py "$OUT.json"
done
