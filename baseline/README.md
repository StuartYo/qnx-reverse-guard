# Running the comparison (Linux RT baseline vs QNX 8.0)

Status 2026-11-07: scripts written, **nothing measured yet**. The Linux
guest and the QNX target both need a WSL2 Ubuntu 24.04 host, which is not
installed on the development laptop yet.

All three platforms run in QEMU on the same laptop with the same guest size
(4 vCPU, 4096 MB) and the same frozen thresholds and protocol
(`config/thresholds.json`, `config/protocol.json`). Every number in the
write-up is generated from the resulting `results/*.json` files by
`tools/compare.py`.

## 0. Host (WSL2 Ubuntu 24.04), once

```
sudo apt update
sudo apt install -y build-essential make python3 qemu-system-x86 qemu-utils cloud-image-utils wget
make test        # C unit tests + Python tests on the host
make smoke       # every scenario 5 times on the host (not a real-time result)
```

## 1. Linux baseline guest

```
bash baseline/linux/make-guest.sh          # downloads Debian 13 cloud image, checks SHA512, boots
# first boot installs linux-image-rt-amd64 and reboots into it
# second terminal:
rsync -a -e "ssh -p 2222 -i ~/rguard-guest/id_guest" ./ rg@localhost:qnx-reverse-guard/
ssh -p 2222 -i ~/rguard-guest/id_guest rg@localhost
cd qnx-reverse-guard
sudo bash baseline/linux/run-in-guest.sh dev 200 42     # first look, ~25 min
sudo bash baseline/linux/run-in-guest.sh final          # 10,000 per scenario, holdout seed
```

What "carefully configured" means here (frozen in `config/protocol.json`):
PREEMPT_RT kernel, protected roles at SCHED_FIFO with `mlockall` and
`oom_score_adj -1000`, the infotainment role in its own cgroup v2 group
(`memory.max 1024M`, no swap, `cpu.max` one CPU), watchdog restart on exit.
`run-in-guest.sh` refuses to run if the kernel is not PREEMPT_RT.

The stop-loss rule (docs/faults.md) is printed at the end of every Linux run:
if Linux already passes 95 % of events in every main scenario, the QNX
comparison has no story and the project falls back to the second topic.

## 2. QNX 8.0 target

Needs the QNX SDP 8.0 (QNX Everywhere licence) and the QEMU quick start
target image, see the QNX docs and `docs/codelab/`.

```
source ~/qnx800/qnxsdp-env.sh
mkqnximage --getip                       # in the image directory, while it runs
bash baseline/qnx/run-on-target.sh <ip> dev 200 42
bash baseline/qnx/run-on-target.sh <ip> final
```

This runs two binaries from the same sources: `PLAT=posix` (exactly the code
Linux runs) and `PLAT=qnx` (pulses and message passing, `src/plat_qnx.c`).

## 3. Table

```
python3 tools/compare.py results/linux-rt-final-seed20261215.json \
    results/qnx-portable-qemu-final-seed20261215.json \
    results/qnx-native-qemu-final-seed20261215.json > docs/results.md
```

## Without any of the above

`python -m unittest discover -s tests` runs on any machine with Python 3: the
shared evaluation vectors, the timing model with positive and negative
controls (`sim/pipeline_sim.py`, model output only), and the
`results.json` checker self-test.
