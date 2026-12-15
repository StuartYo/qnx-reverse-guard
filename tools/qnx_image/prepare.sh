#!/usr/bin/env bash
# Prepare the QNX SDP 8.0 QEMU quick start image for the measurements, without
# a password: the image's accounts all have passwords and its sshd refuses
# root, so we rebuild only the boot image (IFS) with one extra boot script,
# proc/boot/rg_inject.sh, that
#   1. writes the host's ~/.ssh/id_ed25519.pub to /data/home/root/.ssh/authorized_keys
#   2. starts a second sshd on port 2200: key only, root allowed, no PAM.
# Every other IFS file is taken byte for byte from the prebuilt ifs.bin
# (dumpifs -x), and the system/data partitions are not touched.
# The VM is only reachable through QEMU user networking on 127.0.0.1.
#
#   cd ~/qnx800/images/qemu && sh unpack_qemu_image.sh     # once
#   bash tools/qnx_image/prepare.sh                         # writes output/ifs.rg.bin
#   bash tools/qnx_vm.sh run
#
# Do NOT run `mkqnximage --build` on the quick start image: the image was
# built on QNX's CI and the rebuild cannot find its package tree, which
# leaves an empty ifs.bin (we hit this on 2026-12-15 and had to unpack again).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
source ~/qnx800/qnxsdp-env.sh >/dev/null
[ -f ~/.ssh/id_ed25519.pub ] || ssh-keygen -q -t ed25519 -N '' -f ~/.ssh/id_ed25519
cd ~/qnx800/images/qemu/qemu/output
[ -f ifs.bin.orig ] || cp ifs.bin ifs.bin.orig
rm -rf ~/ifs_x ~/ifs_fake && mkdir ~/ifs_x ~/ifs_fake
(cd ~/ifs_x && dumpifs -x ~/qnx800/images/qemu/qemu/output/ifs.bin.orig >/dev/null 2>&1 || true)
python3 "$HERE/make_ifs_build.py"
cd ..
mkifs output/build/ifs.rg.build output/ifs.rg.bin
dumpifs output/ifs.bin.orig | awk '{print $NF}' | grep -v '=' | sort > /tmp/ifs-old.lst
dumpifs output/ifs.rg.bin   | awk '{print $NF}' | grep -v '=' | sort > /tmp/ifs-new.lst
echo "files added to the IFS (expected: proc/boot/rg_inject.sh only):"
diff /tmp/ifs-old.lst /tmp/ifs-new.lst | grep '^[<>]' || true
