#!/usr/bin/env bash
# Boot the QNX SDP 8.0 QEMU quick start image the way every measurement in
# results/ was taken, and talk to it.
#
#   bash tools/qnx_vm.sh run         # foreground: boots QEMU, serial console log in $LOG
#   bash tools/qnx_vm.sh ssh [cmd]   # ssh root@QNX (port forward 127.0.0.1:$PORT -> 22)
#   bash tools/qnx_vm.sh put FILE... # scp files to /data/rg on the target
#   bash tools/qnx_vm.sh get REMOTE LOCAL
#   bash tools/qnx_vm.sh console 'cmd'   # run one command on the serial console (root shell)
#   bash tools/qnx_vm.sh stop
#
# Guest size: 4 vCPU (config/protocol.json) and 2048 MB RAM. protocol.json
# says 4096 MB; the laptop could not spare it on 2026-12-15, so every QNX
# run used 2048 MB and results/*.env.txt records it (see docs/faults.md).
#
# Networking is QEMU user mode (no bridge, no sudo): the guest gets DHCP
# 10.0.2.15 and its sshd is forwarded to 127.0.0.1:$PORT on the host.
# The prebuilt quick start image is used unchanged (no mkqnximage rebuild):
# its serial console is a root shell, which tools/qnx_vm.sh uses once to add
# the host's ssh public key to /data/home/root/.ssh/authorized_keys.
set -euo pipefail

IMG="${QNX_IMG:-$HOME/qnx800/images/qemu/qemu}"
PORT="${QNX_SSH_PORT:-2240}"
SOCK="${QNX_SERIAL_SOCK:-/tmp/qnx-serial.sock}"
LOG="${QNX_SERIAL_LOG:-/tmp/qnx-serial.log}"
SMP=4
MEM=2048
KEY="$HOME/.ssh/id_ed25519"
SSHOPT=(-i "$KEY" -p "$PORT" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null
        -o LogLevel=ERROR -o ConnectTimeout=5)

cmd="${1:-}"; shift || true
case "$cmd" in
run)
  cd "$IMG"
  KVM=(-cpu max)
  [[ -w /dev/kvm ]] && KVM=(-enable-kvm -cpu host)
  rm -f "$SOCK" "$LOG"
  echo "qnx_vm: smp=$SMP mem=${MEM}M kvm=$([[ -w /dev/kvm ]] && echo yes || echo no) ssh=127.0.0.1:$PORT"
  exec qemu-system-x86_64 "${KVM[@]}" -smp "$SMP" -m "$MEM" \
    -drive file=output/disk-qemu.vmdk,if=ide,id=drv0 \
    -netdev user,id=net0,hostfwd=tcp:127.0.0.1:"$PORT"-:2200 \
    -device virtio-net-pci,netdev=net0 \
    -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0 \
    -kernel output/ifs.rg.bin -pidfile output/qemu.pid -display none -monitor none \
    -chardev socket,id=s0,path="$SOCK",server=on,wait=off,logfile="$LOG" \
    -serial chardev:s0
  ;;
console)
  python3 "$(dirname "$0")/qnx_console.py" "$SOCK" "$@"
  ;;
ssh)
  exec ssh "${SSHOPT[@]}" root@127.0.0.1 "$@"
  ;;
put)
  ssh "${SSHOPT[@]}" root@127.0.0.1 "mkdir -p /data/rg"
  exec scp -O -i "$KEY" -P "$PORT" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null \
    -o LogLevel=ERROR "$@" root@127.0.0.1:/data/rg/
  ;;
get)
  exec scp -O -i "$KEY" -P "$PORT" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null \
    -o LogLevel=ERROR root@127.0.0.1:"$1" "$2"
  ;;
stop)
  [[ -f "$IMG/output/qemu.pid" ]] && kill "$(cat "$IMG/output/qemu.pid")" 2>/dev/null || true
  ;;
*)
  sed -n '2,20p' "$0"; exit 2
  ;;
esac
