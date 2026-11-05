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

## Planned additions (not frozen yet, added before the first Linux run)

* **F4-K, kernel-side display fault (Linux only).** On Linux the real display
  driver runs in the kernel, so "restart the display driver" means a kernel
  oops. Inside the Linux QEMU guest a small test module will trigger one with
  `panic_on_oops=1` (common in automotive builds) and we time how long until
  the first frame is back. On QNX the same fault is F4.
* **F7, priority inversion.** `ivi` holds a lock the compositor needs while a
  medium-priority storm runs; tests priority inheritance on both systems.
