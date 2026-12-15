# Architecture: rear-view camera deadline guard

Goal: after the driver selects reverse, the rear-view image is on screen within
2.0 s (FMVSS No. 111, 49 CFR 571.111 S5.5.3) and stays smooth, no matter what
the infotainment software is doing at that moment. We prove it by injecting
faults into the infotainment side and timing tens of thousands of backing events.

> **Simulated data.** There is no real camera. `camsim` generates synthetic
> frames (moving gradient plus a "SIM" block mark in the corner). Every timing
> number is a relative measurement on the platform recorded in `results.json`.

## 1. Processes

| Role | What it does | Priority (SCHED_FIFO) | Allowed to fail? |
|---|---|---|---|
| `camsim` | Camera source. Writes 160x120 frames at 30 fps into a ring, each with sequence number, timestamp and checksum. **Simulated data.** | 60 | No (protected path) |
| `rvc` | Rear-view compositor. On reverse, takes the newest camera frame, verifies the checksum, draws the parking guide lines and publishes it to the display. Drains at most 8 HMI messages per tick. | 55 | No (protected path) |
| `disp` | Display driver simulator. Scans out at 60 Hz, timestamps the first rear-view frame of each backing event and counts distinct frames shown. | 58 | Yes: fault F4 kills it, it must come back in time |
| `ivi` | Infotainment load and fault injector: crash loop, memory exhaustion, CPU storm, HMI queue flood. | normal (F3b: 57) | Yes, by design |
| `supervise` | Watchdog. Spawns the four roles above and restarts any that exits. | 62 | No |
| `bench` | Measurement harness. Plays the gear selector, injects faults, measures latency and drops, writes `results.json`. | 63 | n/a (instrument) |

All six roles are one binary (`rguard <role>`) so the same build runs on every
platform.

## 2. Data path and what we measure

```
 gear selector (bench)            reverse=1, epoch++, t_rev
          |
          v
 camsim --ring(8)--> rvc --out_word(epoch,seq)--> disp --scan-out @60 Hz
 30 fps               guide lines                  first frame of epoch: t_first
```

* **Latency** per backing event = `t_first - t_rev`, both from `CLOCK_MONOTONIC`.
* **Dropped frames** per event = camera frames produced between the first shown
  frame and the end of the hold window that never reached the screen
  (1 frame in flight is allowed at the cut-off).
* **Max gap** = longest time the screen showed the same camera frame.
* Statistics that survive a display restart live in shared memory, not in `disp`.

Timing budget against the 2.0 s deadline (target, to be measured):
compositor wake-up ≤ 2 ms, next camera frame ≤ 33 ms, next vsync ≤ 17 ms, so a
healthy path needs well under 100 ms. The remaining ~1.9 s is the margin the
faults are allowed to eat; a display-driver restart has to fit inside it.

## 3. Which QNX mechanisms carry the guarantee

The portable code uses plain POSIX so that QNX and Linux run identical code.
All OS-specific calls sit behind one interface, `src/plat.h`:
`src/plat_posix.c` (polling + POSIX message queue) and `src/plat_qnx.c`
(frame-ready pulses + `MsgSend`/`MsgReceive` HMI thread). On QNX both are
built (`PLAT=posix` and `PLAT=qnx`) and measured against each other, so each
swapped mechanism shows its own effect. All measurement arithmetic is in
`src/eval.c` (no OS calls), mirrored in Python and pinned by shared test
vectors. Status 2026-12-15: both builds compiled with qcc (SDP 8.0) and run on
the QNX 8.0 QEMU quick start image; the target checks are marked VERIFIED or
NOT IMPLEMENTED in `src/plat_qnx.c`. Rows below in *italics* are design
alternatives that are **not implemented** (no APS, HAM or resource manager in
this build).

| Concern | Portable skeleton (both OSes) | QNX 8.0 native | Linux baseline equivalent |
|---|---|---|---|
| Isolation of a crashing component | separate processes | microkernel: drivers, display and camera stacks are user-space processes; a crash cannot take the kernel down | separate processes, but the real display (DRM/KMS) and camera (V4L2) drivers live in the kernel |
| Camera → compositor transport | shared-memory ring + polling every 2 ms | frame-ready **pulses** (`MsgSendPulse`) instead of polling (implemented); *camera as a resource manager (`/dev/cam0`): not implemented* | V4L2 buffers + `poll()` |
| HMI requests into the compositor | POSIX message queue, bounded drain | synchronous **message passing** (`MsgSend`/`MsgReceive`) with **priority inheritance**: a low-priority flooder is served at its own priority | POSIX mqueue / D-Bus, no priority inheritance across the queue |
| CPU protection | SCHED_FIFO priorities | priorities; the pulse carries the sender's priority to the compositor (measured, see docs/faults.md); *adaptive partitioning: not in the quick start image, not implemented* | PREEMPT_RT kernel + SCHED_FIFO; `cgroup v2 cpu.max` for the infotainment group (only throttles SCHED_OTHER) |
| Memory exhaustion | `mlockall` on protected roles, memory cap on `ivi` | same as portable (`mlockall`); *per-process `RLIMIT_AS`: not implemented* | `cgroup v2 memory.max` on the infotainment group, `oom_score_adj=-1000` on protected roles |
| Restart after failure | `supervise` (fork/exec, restart on exit) | `supervise` (same code); *HAM: not in the quick start image, not implemented* | `systemd` `Restart=always`, `WatchdogSec=` |
| Post-mortem | core dumps disabled during crash loops | *`dumper`, `slogger2`, `tracelogger` are in the image but not used by this project* | `systemd-coredump`, journald, ftrace |

Checked on the QNX 8.0 QEMU quick start image (20260902) on 2026-12-15:
`tracelogger`, `dumper`, `slogger2`, `hogs` and the `mqueue` server are
present; `ham` and `aps` are not. Everything that needs them stays on the
portable path.

## 4. Fair A/B rules (QNX vs Linux)

1. Same source tree, same `rguard` options, same seed, same frozen thresholds
   (`config/thresholds.json`).
2. Same emulator and resources: both guests run in QEMU on the same laptop with
   the same vCPU count and RAM. The Linux guest runs a PREEMPT_RT kernel, the
   protected roles get SCHED_FIFO, the infotainment role gets its own cgroup.
   The Linux baseline is configured the way a careful engineer would, not as a
   straw man.
3. Numbers are relative (QEMU on a Windows laptop). We report p50/p99/p99.9/max
   and violation counts, never an absolute hard real-time claim.
4. Where the realistic Linux design differs (display driver in the kernel), the
   fault is modelled both ways and both results are published.

## 5. Build targets

| Target | Command | Purpose |
|---|---|---|
| QNX 8.0 x86_64 (QEMU) | `source ~/qnx800/qnxsdp-env.sh && make TARGET=qnx` | the entry |
| Linux (PREEMPT_RT guest, or WSL2 for a first look) | `make` | baseline |
| MSYS2 / Cygwin | `make` | compile check and smoke run only |

`make test` runs the percentile unit test and the `results.json` checker
self-test; `make smoke` runs every scenario 5 times and checks the output.
