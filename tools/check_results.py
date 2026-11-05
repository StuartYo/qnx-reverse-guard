#!/usr/bin/env python3
"""Consistency test for results.json (the single source of every number).

Checks:
  1. the SIMULATED-data notice is present
  2. thresholds in results.json == config/thresholds.json == src/thresholds.h
  3. every summary number (percentiles, violations, pass rate, verdict) is
     recomputed from the raw per-event samples and must match
  4. --stop-loss: on a Linux baseline file, report whether Linux already meets
     the bar in the main scenarios (if so, the project topic is dropped)

Usage:
  python3 tools/check_results.py results.json
  python3 tools/check_results.py --stop-loss linux-results.json
  python3 tools/check_results.py --self-test
"""
import copy
import json
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOL = 0.002  # samples are printed with 3 decimals


def percentile(values, p):
    """Nearest rank, identical to src/stats.c."""
    if not values:
        return 0.0
    c = sorted(values)
    rank = math.ceil(p * len(c) / 100.0 - 1e-9)
    rank = min(max(rank, 1), len(c))
    return c[rank - 1]


def load_frozen():
    with open(os.path.join(ROOT, "config", "thresholds.json"), encoding="utf-8") as f:
        cfg = json.load(f)
    with open(os.path.join(ROOT, "src", "thresholds.h"), encoding="utf-8") as f:
        hdr = dict(re.findall(r"#define\s+RG_(\w+)\s+([0-9.]+)", f.read()))
    return cfg, hdr


def check_header_vs_config(cfg, hdr, errs):
    pairs = {
        "FIRST_FRAME_DEADLINE_MS": "first_frame_deadline_ms",
        "MAX_DEADLINE_VIOLATIONS": "max_deadline_violations",
        "MIN_EVENT_PASS_RATE": "min_event_pass_rate",
        "CAMERA_FPS": "camera_fps",
        "DISPLAY_HZ": "display_hz",
        "HOLD_MS": "hold_ms",
        "COOL_MS": "cool_ms",
        "FINAL_RUNS_PER_SCENARIO": "final_runs_per_scenario",
        "LINUX_STOP_LOSS_PASS_RATE": "linux_stop_loss_pass_rate",
    }
    for h, c in pairs.items():
        if h not in hdr or float(hdr[h]) != float(cfg[c]):
            errs.append(f"thresholds.h RG_{h}={hdr.get(h)} != thresholds.json {c}={cfg[c]}")
    for sid, budget in cfg["drop_budget_frames"].items():
        key = "DROP_BUDGET_" + sid
        if key not in hdr or int(hdr[key]) != budget:
            errs.append(f"thresholds.h RG_{key}={hdr.get(key)} != thresholds.json {budget}")


def check(doc, cfg, hdr):
    errs = []
    check_header_vs_config(cfg, hdr, errs)
    if "SIMULATED" not in doc.get("data_notice", ""):
        errs.append("data_notice must say SIMULATED")
    th = doc.get("thresholds", {})
    for k, v in th.items():
        if k not in cfg or float(cfg[k]) != float(v):
            errs.append(f"results threshold {k}={v} differs from frozen {cfg.get(k)}")
    deadline = cfg["first_frame_deadline_ms"]
    for sc in doc.get("scenarios", []):
        sid = sc["id"]
        if sc.get("verdict") == "SKIPPED":
            if not sc.get("skip_reason"):
                errs.append(f"{sid}: skipped without reason")
            continue
        budget = cfg["drop_budget_frames"].get(sid)
        if budget is None or sc["drop_budget_frames"] != budget:
            errs.append(f"{sid}: drop budget {sc['drop_budget_frames']} != frozen {budget}")
            budget = sc["drop_budget_frames"]
        lat, drops = sc["samples_latency_ms"], sc["samples_drops"]
        n = sc["runs"]
        if len(lat) != n or len(drops) != n or len(sc["samples_max_gap_ms"]) != n:
            errs.append(f"{sid}: sample count != runs ({n})")
            continue
        want = {
            "p50": percentile(lat, 50), "p99": percentile(lat, 99),
            "p99_9": percentile(lat, 99.9), "max": max(lat), "mean": sum(lat) / n,
        }
        for k, v in want.items():
            if abs(sc["latency_ms"][k] - v) > TOL:
                errs.append(f"{sid}: latency {k}={sc['latency_ms'][k]} recomputed {v:.3f}")
        viol = sum(1 for x in lat if x > deadline)
        passed = sum(1 for x, d in zip(lat, drops) if x <= deadline and d <= budget)
        if sc["deadline_violations"] != viol:
            errs.append(f"{sid}: violations {sc['deadline_violations']} recomputed {viol}")
        if sc["pass_events"] != passed:
            errs.append(f"{sid}: pass_events {sc['pass_events']} recomputed {passed}")
        rate = passed / n
        if abs(sc["pass_rate"] - rate) > 1e-6:
            errs.append(f"{sid}: pass_rate {sc['pass_rate']} recomputed {rate:.6f}")
        ok = viol <= cfg["max_deadline_violations"] and rate >= cfg["min_event_pass_rate"]
        if sc["verdict"] != ("PASS" if ok else "FAIL"):
            errs.append(f"{sid}: verdict {sc['verdict']} recomputed {'PASS' if ok else 'FAIL'}")
    return errs


def stop_loss(doc, cfg):
    """True if the baseline already meets the bar in every main scenario."""
    bar = cfg["linux_stop_loss_pass_rate"]
    rates = {sc["id"]: sc.get("pass_rate") for sc in doc["scenarios"]}
    missing = [s for s in cfg["main_scenarios"] if rates.get(s) is None]
    lines = [f"  {s}: pass_rate={rates.get(s)}" for s in cfg["main_scenarios"]]
    if missing:
        return None, lines + [f"  missing scenarios: {missing}"]
    return all(rates[s] >= bar for s in cfg["main_scenarios"]), lines


def fixture():
    """Synthetic test fixture for the checker itself (not a measurement)."""
    lat = [100.0 + i for i in range(1000)]
    drops = [0] * 1000
    gaps = [33.3] * 1000
    return {
        "schema": 1,
        "data_notice": "SIMULATED DATA: checker self-test fixture, not a measurement.",
        "platform": {"build": "fixture"},
        "thresholds": {"first_frame_deadline_ms": 2000, "min_event_pass_rate": 0.999},
        "scenarios": [{
            "id": "F1_ivi_crash", "drop_budget_frames": 0, "runs": 1000, "verdict": "PASS",
            "latency_ms": {"p50": percentile(lat, 50), "p99": percentile(lat, 99),
                           "p99_9": percentile(lat, 99.9), "max": max(lat),
                           "mean": sum(lat) / len(lat)},
            "deadline_violations": 0, "timeouts": 0, "pass_events": 1000, "pass_rate": 1.0,
            "samples_latency_ms": lat, "samples_drops": drops, "samples_max_gap_ms": gaps,
        }],
    }


def self_test(cfg, hdr):
    good = fixture()
    errs = check(good, cfg, hdr)
    if errs:
        print("self-test: clean fixture rejected:", *errs, sep="\n  ")
        return 1
    tampered = []
    t = copy.deepcopy(good); t["scenarios"][0]["latency_ms"]["p99"] = 50.0; tampered.append(("edited p99", t))
    t = copy.deepcopy(good); t["scenarios"][0]["samples_latency_ms"][5] = 2500.0; tampered.append(("hidden 2 s violation", t))
    t = copy.deepcopy(good); t["data_notice"] = "real camera"; tampered.append(("missing SIMULATED notice", t))
    t = copy.deepcopy(good); t["thresholds"]["first_frame_deadline_ms"] = 3000; tampered.append(("loosened deadline", t))
    t = copy.deepcopy(good); t["scenarios"][0]["drop_budget_frames"] = 5; tampered.append(("loosened drop budget", t))
    bad = 0
    for name, doc in tampered:
        if check(doc, cfg, hdr):
            print(f"ok   detects {name}")
        else:
            print(f"FAIL does not detect {name}")
            bad += 1
    print("ok   clean fixture accepted")
    print("self-test:", "all passed" if not bad else f"{bad} failure(s)")
    return 1 if bad else 0


def main(argv):
    cfg, hdr = load_frozen()
    if argv[:1] == ["--self-test"]:
        return self_test(cfg, hdr)
    if argv[:1] == ["--stop-loss"] and len(argv) == 2:
        with open(argv[1], encoding="utf-8") as f:
            doc = json.load(f)
        errs = check(doc, cfg, hdr)
        if errs:
            print("results.json inconsistent:", *errs, sep="\n  ")
            return 1
        hit, lines = stop_loss(doc, cfg)
        print("\n".join(lines))
        if hit is None:
            print("stop-loss: cannot decide (main scenarios missing)")
            return 1
        print("STOP-LOSS TRIGGERED: baseline meets the bar, fall back to topic 2" if hit
              else "stop-loss not triggered: baseline misses the bar in at least one main scenario")
        return 3 if hit else 0
    if len(argv) != 1:
        print(__doc__)
        return 2
    with open(argv[0], encoding="utf-8") as f:
        doc = json.load(f)
    errs = check(doc, cfg, hdr)
    if errs:
        print("results.json inconsistent:", *errs, sep="\n  ")
        return 1
    print(f"results.json consistent ({len(doc['scenarios'])} scenario(s))")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
