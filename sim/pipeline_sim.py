#!/usr/bin/env python3
"""Timing MODEL of the rear-view pipeline, for testing the harness logic.

This is not a measurement and not a claim about QNX or Linux. It exists so the
fault-injection schedule, the drop arithmetic and the verdict logic can be
tested on a machine without a C compiler, including the negative controls
("does the meter actually catch a 2 s miss?"). All numbers it prints are
SIMULATED MODEL output.

Model (times in ms, reverse selected at t = 0):
  camsim  frames every 1000/30 ms, random phase
  rvc     wakes every 2 ms (mode "poll") or 0.05 ms after each frame
          (mode "pulse"); it cannot run inside a stall window; when it
          wakes it publishes the newest complete camera frame
  disp    scans out every 1000/60 ms; it is dead during a restart window and
          its vsync phase restarts when it comes back
The observation it produces is exactly what bench reads from shared memory
(src/bench.c run_event), and it goes through the same evaluation code
(tools/rg_eval.py, mirror of src/eval.c).

  python sim/pipeline_sim.py --out build/model-results.json
"""
import argparse
import json
import math
import os
import random
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import rg_eval  # noqa: E402

CAM_T = 1000.0 / 30
VSYNC_T = 1000.0 / 60
POLL_T = 2.0
TIMEOUT_MS = 4000.0
F_CRASH, F_MEM, F_CPU, F_CPU_HI, F_MQ, F_DISPKILL = 1, 2, 4, 8, 16, 32


def simulate_event(rng, *, mode="poll", stalls=(), restart=None, hold_ms=1000.0, seq0=1000):
    """Return the raw observation dict for one backing event.

    stalls  : list of (start, end) windows in which rvc cannot run
    restart : (kill_at, duration) display-driver restart, or None
    """
    cam_phase = rng.uniform(0, CAM_T)
    rvc_phase = rng.uniform(0, POLL_T)
    vs_phase = rng.uniform(0, VSYNC_T)
    horizon = TIMEOUT_MS + CAM_T

    # camera frames: (time, seq); seq of the frame at index k is seq0 + k
    k0 = -int(math.ceil(2 * CAM_T / CAM_T))
    frames = []
    k = k0
    while True:
        t = cam_phase + k * CAM_T
        if t > horizon:
            break
        frames.append((t, seq0 + k))
        k += 1

    def newest_frame(t):
        best = None
        for ft, fs in frames:
            if ft <= t:
                best = fs
            else:
                break
        return best

    def stalled_until(t):
        for a, b in stalls:
            if a <= t < b:
                return b
        return None

    # rvc wake-ups (only from t >= 0 matter: reverse is off before)
    if mode == "poll":
        wakes = [rvc_phase + j * POLL_T for j in range(int(horizon / POLL_T) + 2)]
    else:
        wakes = [ft + 0.05 for ft, _ in frames if ft + 0.05 >= 0] + [0.0]
        wakes += [rvc_phase + j * POLL_T for j in range(int(horizon / POLL_T) + 2)
                  if not stalls]  # the 2 ms tick stays as a timeout fallback
    eff = set()
    for w in wakes:
        if w < 0:
            continue
        s = stalled_until(w)
        eff.add(round(s if s is not None else w, 6))
    published = []  # (time, seq), non-decreasing seq
    last = None
    for w in sorted(eff):
        fs = newest_frame(w)
        if fs is not None and fs != last:
            published.append((w, fs))
            last = fs

    def shown_at(t):
        best = None
        for pt, ps in published:
            if pt <= t:
                best = ps
            else:
                break
        return best

    # display vsyncs
    vs = []
    t = vs_phase
    if restart:
        kill_at, dur = restart
        back = kill_at + dur
    while t <= horizon:
        if restart and kill_at <= t < back:
            t = back + rng.uniform(0, VSYNC_T)  # driver comes back, new phase
            continue
        if t >= 0:
            vs.append(t)
        t += VSYNC_T

    first_t = first_seq = None
    distinct = 0
    prev = None
    last_change = None
    max_gap = 0.0
    for v in vs:
        s = shown_at(v)
        if s is None:
            continue
        if first_t is None:
            if v > TIMEOUT_MS:
                break
            first_t, first_seq, prev, distinct, last_change = v, s, s, 1, v
        else:
            if v > max(hold_ms, first_t):
                break
            if s != prev:
                max_gap = max(max_gap, v - last_change)
                prev, last_change = s, v
                distinct += 1
    end = max(hold_ms, first_t) if first_t is not None else hold_ms
    cam_end = newest_frame(end)
    t0 = 10_000_000_000  # arbitrary monotonic origin, ns
    return {
        "t_rev_ns": t0,
        "first_ts_ns": 0 if first_t is None else t0 + int(round(first_t * 1e6)),
        "first_seq": first_seq or 0,
        "last_seq": prev or 0,
        "cam_end_seq": cam_end,
        "distinct": distinct,
        "max_gap_ns": int(round(max_gap * 1e6)),
    }


# How each scenario is modelled. These are assumptions for testing the
# harness, chosen to exercise both outcomes; they are not predictions.
def scenario_model(sid, rng_c, model):
    """Return kwargs for simulate_event; rng_c is the C-compatible schedule RNG,
    called in the same order as src/bench.c so a seed replays the same offsets."""
    masks = {"F0_baseline": 0, "F1_ivi_crash": F_CRASH, "F2_mem_exhaust": F_MEM,
             "F3a_cpu_storm": F_CPU, "F3b_cpu_storm_hiprio": F_CPU_HI,
             "F4_display_restart": F_DISPKILL, "F5_queue_flood": F_MQ,
             "F6_combined": F_CRASH | F_MEM | F_CPU | F_MQ | F_DISPKILL}
    mask = masks[sid]
    if mask & ~F_DISPKILL:
        rng_c.range(100, 600)  # pre-fault delay, no effect in the model
    kw = {"stalls": list(model.get("stalls", {}).get(sid, []))}
    if mask & F_DISPKILL:
        off = rng_c.range(-200, 500)
        kw["restart"] = (float(off), model.get("restart_ms", 300.0))
    return kw


def run(scenarios, runs, seed, model, mode, label):
    with open(os.path.join(ROOT, "config", "thresholds.json"), encoding="utf-8") as f:
        th = json.load(f)
    cfg = rg_eval.cfg_from_thresholds(th)
    rng_c = rg_eval.Rng(seed)
    rng_p = random.Random(seed)
    out = []
    for sid in scenarios:
        budget = th["drop_budget_frames"][sid]
        evs = []
        for _ in range(runs):
            kw = scenario_model(sid, rng_c, model)
            obs = simulate_event(rng_p, mode=mode, **kw)
            evs.append(rg_eval.eval_event(cfg, obs))
        s = rg_eval.summarize(cfg, evs, budget)
        lat = [e["lat_ms"] for e in evs]
        out.append({
            "id": sid, "what": "MODEL: " + model.get("name", "custom"),
            "drop_budget_frames": budget, "runs": runs,
            "verdict": "PASS" if s["pass"] else "FAIL",
            "latency_ms": {"p50": round(rg_eval.percentile(lat, 50), 3),
                           "p99": round(rg_eval.percentile(lat, 99), 3),
                           "p99_9": round(rg_eval.percentile(lat, 99.9), 3),
                           "max": round(max(lat), 3), "mean": round(sum(lat) / runs, 3)},
            "deadline_violations": s["violations"], "timeouts": s["timeouts"],
            "pass_events": s["pass_events"], "pass_rate": round(s["pass_rate"], 6),
            "restarts": {}, "samples_latency_ms": [round(x, 3) for x in lat],
            "samples_drops": [e["drops"] for e in evs],
            "samples_max_gap_ms": [round(e["max_gap_ms"], 3) for e in evs],
        })
    keys = ["first_frame_deadline_ms", "max_deadline_violations", "min_event_pass_rate",
            "camera_fps", "display_hz", "hold_ms", "cool_ms", "final_runs_per_scenario",
            "linux_stop_loss_pass_rate"]
    return {
        "schema": 1,
        "data_notice": "SIMULATED DATA, MODEL OUTPUT: produced by sim/pipeline_sim.py, a timing "
                       "model used to test the harness. Not a measurement of any operating system.",
        "platform": {"build": "python-model", "plat": mode, "seed": seed, "label": label},
        "thresholds": {k: th[k] for k in keys},
        "scenarios": out,
    }


IMPLEMENTED = ["F0_baseline", "F1_ivi_crash", "F2_mem_exhaust", "F3a_cpu_storm",
               "F3b_cpu_storm_hiprio", "F4_display_restart", "F5_queue_flood", "F6_combined"]
HEALTHY = {"name": "healthy path, display restart 300 ms", "restart_ms": 300.0}


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--runs", type=int, default=200)
    ap.add_argument("--seed", type=int, default=20261107)
    ap.add_argument("--mode", choices=["poll", "pulse"], default="poll")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "model-results.json"))
    a = ap.parse_args(argv)
    sids = IMPLEMENTED  # F7 and F4K have frozen budgets but no implementation yet
    doc = run(sids, a.runs, a.seed, HEALTHY, a.mode, "model-healthy")
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, "w", encoding="utf-8") as f:
        json.dump(doc, f, indent=1)
    for sc in doc["scenarios"]:
        print(f"{sc['id']:22s} p50={sc['latency_ms']['p50']:7.2f} p99={sc['latency_ms']['p99']:7.2f} "
              f"max_drops={max(sc['samples_drops']):2d} {sc['verdict']}  (MODEL)")
    print("wrote", os.path.relpath(a.out, ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
