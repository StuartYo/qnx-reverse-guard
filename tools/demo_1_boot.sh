#!/usr/bin/env bash
# Demo 1: boot QNX SDP 8.0 in QEMU and show what it is.
# Prereq: tools/qnx_image/prepare.sh once, and the QNX builds:
#   source ~/qnx800/qnxsdp-env.sh && make TARGET=qnx PLAT=posix && make TARGET=qnx PLAT=qnx
#   qcc -Vgcc_ntox86_64 -O2 -o build/qnx-tools/ipc_demo docs/codelab/code/ipc_demo.c Leaves the VM running for demos 2-5.
source "$(dirname "$0")/demo_common.sh"
record demo_1_boot
$V stop; sleep 1
say "Boot the QNX SDP 8.0 quick start image in QEMU: 4 vCPU, 2048 MB, KVM"
printf '\033[1;32mhost$\033[0m bash tools/qnx_vm.sh run &\n'
( $V run > /tmp/qnx_vm.out 2>&1 & )
# show the serial console while it boots
for i in $(seq 1 120); do [ -f /tmp/qnx-serial.log ] && break; sleep 0.5; done
timeout 90 tail -n +1 -f /tmp/qnx-serial.log | tr -d '\r' | grep --line-buffered -vE '^\s*$|Fontconfig|screen|Screen|Demolauncher' \
  | sed -u '/rg_inject: root sshd/q'
say "QNX is up. Log in over ssh (key only) and ask it what it is"
qnx 'uname -a'
qnx 'pidin info'
qnx 'pidin -F "%a %b %N %p %J" | head -12'
push_target   # binaries and helper scripts for demos 2-5 (not shown)
