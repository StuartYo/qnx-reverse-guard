# Fault list and frozen pass criteria

Frozen on 2026-11-06, before any QNX or Linux measurement. The numbers live in
`config/thresholds.json` and `src/thresholds.h`; `tools/check_results.py`
fails if the two disagree or if a `results.json` was produced with different
values. Changing a threshold after the first real run means every earlier run
is discarded and the change is written in this file with the reason.

Camera data in every scenario is **simulated** (synthetic frames from `camsim`).

## Per-event rule

A backing event passes when both hold:

* first rear-view frame on screen ≤ **2000 ms** after reverse is selected
  (FMVSS No. 111 S5.5.3: "within 2.0 seconds of the start of a backing event");
* dropped camera frames during the 1000 ms hold ≤ the scenario's drop budget.

An event with no frame at all within 4000 ms counts as a deadline violation
with all frames dropped.

## Per-scenario rule

| Rule | Value |
|---|---|
| Deadline violations (> 2000 ms) | **0** |
| Events passing the per-event rule | **≥ 99.9 %** |
| Events for the final evidence run | 10,000 per scenario |
| Hold / cool-down per event | 1000 ms / 200 ms |

## Scenarios

Sustained faults (F1, F2, F3, F5) start at a random point 100–600 ms before
reverse is selected and last until the end of the hold window. F4 fires at a
random point from 200 ms before to 500 ms after reverse. The seed is recorded,
so every run can be replayed.

| ID | Fault | How it is injected | Drop budget | Why this budget |
|---|---|---|---|---|
| F0 | none (positive control) | — | 0 | the healthy path must be perfect, or the harness is wrong |
| F1 | infotainment crash | `ivi` calls `abort()` every time it starts; the watchdog restarts it at once, so it crash-loops for the whole event | 0 | a crash outside the rear-view path must be invisible to it |
| F2 | memory exhaustion | `ivi` allocates and touches 16 MB blocks until `malloc` fails (VM runs, `--mem-cap-mb 0`) or the cap (default 1024 MB on a host machine) | 0 | protected roles pre-allocate and lock their memory |
| F3a | CPU storm, normal priority | `ivi` starts 2 × CPU-count busy threads at normal priority | 0 | priorities alone must cover this |
| F3b | CPU storm, priority misconfiguration | same threads at SCHED_FIFO 57, above the compositor (55) | 0 | models a third-party app with a wrong priority; this is where QNX adaptive partitioning should matter |
| F4 | display driver restart | `bench` sends SIGKILL to `disp`; the watchdog restarts it | 15 (0.5 s of video) | the screen itself is restarting, so some frames are lost; the 2.0 s deadline still applies |
| F5 | message queue flood | `ivi` sends 128-byte HMI messages to the compositor's queue as fast as it can | 0 | the compositor drains at most 8 per tick, so the flood must not delay frames |
| F6 | combined | F1 + F2 + F3a + F4 + F5 at once | 15 | worst case we can build without a kernel fault |

Main scenarios for the Linux stop-loss decision: F1, F2, F3a, F3b, F4, F5.

## Stop-loss against the Linux baseline

If the carefully configured Linux baseline (PREEMPT_RT, SCHED_FIFO, cgroup v2,
systemd restart) reaches a per-event pass rate ≥ **95 %** in **every** main
scenario, the comparison has no story and the project falls back to the
second-ranked topic. `python3 tools/check_results.py --stop-loss linux-results.json`
prints the decision.

## Frozen additions (2026-11-07, before the first Linux run)

Budgets are frozen in `config/thresholds.json`; the scenarios themselves are
not implemented yet. Until they are, results files simply do not contain them.

| ID | Fault | How it will be injected | Drop budget | Platforms |
|---|---|---|---|---|
| F7 | priority inversion | `ivi` holds a mutex the compositor needs (shared, `PTHREAD_PROCESS_SHARED`) while a medium-priority storm runs; run once with `PTHREAD_PRIO_INHERIT` and once without | 0 | both |
| F4K | kernel-side display fault | Linux only: on Linux the real display driver (DRM/KMS) is in the kernel, so a display-driver crash is a kernel oops. A test module triggers one with `panic_on_oops=1` (common in automotive builds); we time until the first frame is back after the guest reboots. On QNX the matching fault is F4 | 15 | Linux |

## Change log

* **2026-11-07, drop formula (before any measurement).** The day-1 formula
  was `drops = (cam_end - first + 1) - 1 - distinct`. It subtracts the
  one-frame "in flight" allowance even when the newest frame was already on
  screen, so one real drop could be hidden. Found by the timing model
  (`tests/test_sim.py`, a 100 ms compositor stall reported 1 drop where 2 or
  3 frames were lost). New formula, in `src/eval.c` and its mirror
  `tools/rg_eval.py`:
  `drops = max(0, (last_shown - first + 1) - distinct) + max(0, (cam_end - last_shown) - 1)`.
  No threshold changed. Test vector "one mid-hold drop, last frame shown"
  pins the case.
* **2026-11-07, protocol frozen** in `config/protocol.json` (guest size,
  seeds, holdout seed, bench options).

## Known cost of the frozen run size

10,000 events per scenario at about 1.6 s each is about 4.4 hours per
scenario, about 35 hours per platform for F0 to F6, and three platforms
(Linux RT, QNX portable, QNX native). This is machine time, not work time,
but the laptop has to stay on. Decision point: after the first 200-event dev
runs, if the schedule does not fit, lower `final_runs_per_scenario` once, for
all platforms, before any final run, and log it here. Lowering it after a
final run is not allowed.

## Measurement log (2026-12-15, the first real runs)

* **Guest memory 2048 MB, not 4096 MB.** `config/protocol.json` was not
  edited. On the measurement day the laptop could not spare 4 GB for the
  guest while other work ran, so every guest (QNX portable, QNX native,
  Linux RT) ran with 4 vCPU and 2048 MB. Same for all platforms, so the A/B
  stays fair; `results/*.env.txt` records it. F2 (memory exhaustion) fills
  whatever the guest has, so it fills 2 GB instead of 4 GB.
* **Run size: dev (200 events per scenario, seed 42), not final.** The final
  holdout (10,000 events, seed 20261215) takes about 35 hours per platform
  (see "Known cost" above) and did not fit before the contest deadline. The
  holdout seed has therefore still never been used. The rule above stands:
  if the final run size is ever lowered, it is lowered once for all
  platforms before any final run and logged here.
* **F3b on QNX native: why the compositor survives.** `pidin` during F3b
  (`results/evidence/qnx-native-pidin-F3b.txt`) shows the compositor's
  frame thread at priority 60, not its configured 55: on QNX a thread that
  receives a pulse runs at the pulse's priority, and camsim sends its
  frame-ready pulses at its own priority (60). The misconfigured storm
  threads (57) therefore no longer outrank the compositor while it handles
  a frame. The portable build has no pulse, its compositor stays at 55
  (`results/evidence/qnx-posix-pidin-F3b.txt`) and starves. This is the
  QNX mechanism doing what it is documented to do, not a changed setting:
  no priority value in the code differs between the two builds.
* **Evidence counters** (`frame_pulses`, `frame_timeouts`) were added to
  the bench log before the dev runs (commit 984578c). They do not change
  any threshold or the results.json format.
* **Control runs (2026-12-15, after the main runs).** Reviewers pointed out
  that the native build changes two things at once: the frame-ready pulse
  carries camsim's priority (60) into the compositor, and the compositor
  blocks in `MsgReceive` instead of polling shared memory every 2 ms. Three
  control runs repeat F3b (200 events, seed 42, same guests) with ONE
  setting changed, through environment variables that are unset in every
  main run: `RG_PULSE_PRIO` (`src/plat_qnx.c`, priority of the pulse) and
  `RG_RVC_PRIO` (`src/roles.c`, the compositor's priority). Scripts:
  `baseline/qnx/run-control.sh`, `baseline/linux/run-control.sh`.
  E1, native build with the pulse at 55: F3b 0 of 200 passed, 200 events
  with no frame within 4000 ms; `pidin` shows the compositor at `55f READY`
  behind the storm threads at `57f RUNNING`
  (`results/evidence/qnx-native-qemu-control-pulse55-pidin-F3b.txt`). So the
  fix in the main run is the priority that travels with the frame, not
  blocking receive by itself.
  E2, Linux PREEMPT_RT with the compositor at 58: 58 is above the storm threads (57) but below 60, the priority the QNX native compositor actually runs at while it handles a frame (`60f RECEIVE` in `results/evidence/qnx-native-pidin-F3b.txt`). 0 of 200 events late, slowest first frame 18.6 ms (main run: 199 with no frame within 4000 ms); 8 of 200 events dropped frames (up to 89, budget 0); 192 of 200 passed; F3b FAIL.
  E3 (added after reviewers pointed out that E2's 58 is below the QNX native compositor's effective 60), Linux PREEMPT_RT with the compositor at 60, same guest (4 vCPU, 2048 MB), same script (`sudo bash baseline/linux/run-control.sh 60 200 42`): 0 of 200 events late, slowest first frame 18.2 ms; 6 of 200 events dropped frames (up to 12, budget 0); 194 of 200 passed; F3b FAIL (`results/linux-rt-qemu-control-rvc60-seed42.json`). The cause of the dropped frames in E2 and E3 was not investigated. Both ran with `sched_rt_runtime_us` 950000, the kernel's default RT throttling, not turned off (`results/linux-rt-qemu-control-rvc*-seed42.env.txt`).
  Table: `docs/results.md`, "Control runs". No threshold changed.
