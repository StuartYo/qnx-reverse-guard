#!/usr/bin/env bash
# Build and boot the Linux baseline guest: Debian 13 + PREEMPT_RT kernel in
# QEMU, with the same vCPU and RAM as the QNX guest (config/protocol.json).
#
# Runs inside WSL2 Ubuntu 24.04. Needs (one-time, with sudo, done by the user):
#   sudo apt install -y qemu-system-x86 qemu-utils cloud-image-utils wget
# Status 2026-11-07: written, NOT YET RUN (no Linux distribution installed yet).
#
#   bash baseline/linux/make-guest.sh            # first time: download + build
#   bash baseline/linux/make-guest.sh --boot     # later: just boot it
# Then, from another WSL terminal: ssh -p 2222 rg@localhost
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="${RG_GUEST_DIR:-$HOME/rguard-guest}"
SMP=4
MEM=2048   # same as the QNX guest on 2026-12-15 (protocol.json says 4096; see docs/faults.md)
# Official Debian cloud image (cloud.debian.org). "genericcloud" has no
# hardware drivers beyond virtio, which is what QEMU provides.
IMG_URL="https://cloud.debian.org/images/cloud/trixie/latest/debian-13-genericcloud-amd64.qcow2"
SUMS_URL="https://cloud.debian.org/images/cloud/trixie/latest/SHA512SUMS"

mkdir -p "$WORK"
cd "$WORK"

if [[ "${1:-}" != "--boot" ]]; then
  if [[ ! -f base.qcow2 ]]; then
    wget -O base.qcow2 "$IMG_URL"
    wget -O SHA512SUMS "$SUMS_URL"
    want="$(grep ' debian-13-genericcloud-amd64.qcow2$' SHA512SUMS | cut -d' ' -f1)"
    have="$(sha512sum base.qcow2 | cut -d' ' -f1)"
    [[ -n "$want" && "$want" == "$have" ]] || { echo "checksum mismatch"; exit 1; }
  fi
  qemu-img create -f qcow2 -F qcow2 -b base.qcow2 guest.qcow2 20G
  # ssh key for the guest only (never committed; lives in $WORK)
  [[ -f id_guest ]] || ssh-keygen -q -t ed25519 -N '' -f id_guest
  sed "s|@PUBKEY@|$(cat id_guest.pub)|" "$HERE/user-data.yaml" > user-data
  printf 'instance-id: rguard-linux-rt\nlocal-hostname: rguard-linux\n' > meta-data
  cloud-localds seed.iso user-data meta-data
fi

KVM=()
if [[ -w /dev/kvm ]]; then KVM=(-enable-kvm -cpu host); else KVM=(-cpu max); fi
echo "booting: smp=$SMP mem=${MEM}M kvm=$([[ ${#KVM[@]} -gt 2 || ${KVM[0]} == -enable-kvm ]] && echo yes || echo no)"
echo "first boot installs the RT kernel and reboots once (cloud-init); wait for the login prompt"
exec qemu-system-x86_64 "${KVM[@]}" -smp "$SMP" -m "$MEM" \
  -drive file=guest.qcow2,if=virtio \
  -drive file=seed.iso,if=virtio,format=raw \
  -netdev user,id=n0,hostfwd=tcp:127.0.0.1:2222-:22 -device virtio-net-pci,netdev=n0 \
  -nographic -serial mon:stdio
