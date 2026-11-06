"""Python mirror of src/eval.c. Must give identical results.

tests/vectors.json is the contract between the two; tests/test_eval.py checks
this file against it, tests/test_eval.c checks the C code against the same
vectors (via the generated tests/vectors.h).
"""
import math

MASK32 = 0xFFFFFFFF


class Rng:
    """32-bit LCG, identical to rg_rng_range() in src/eval.c."""

    def __init__(self, seed):
        self.s = seed & MASK32

    def range(self, lo, hi):
        self.s = (self.s * 1103515245 + 12345) & MASK32
        return lo + (self.s >> 16) % (hi - lo + 1)


DEFAULT_CFG = {
    "deadline_ms": 2000, "timeout_ms": 4000, "camera_fps": 30, "hold_ms": 1000,
    "inflight_allow": 1, "max_violations": 0, "min_pass_rate": 0.999,
}


def cfg_from_thresholds(th):
    c = dict(DEFAULT_CFG)
    c["deadline_ms"] = th["first_frame_deadline_ms"]
    c["camera_fps"] = th["camera_fps"]
    c["hold_ms"] = th["hold_ms"]
    c["max_violations"] = th["max_deadline_violations"]
    c["min_pass_rate"] = th["min_event_pass_rate"]
    return c


def eval_event(c, o):
    """o: dict with t_rev_ns, first_ts_ns, first_seq, last_seq, cam_end_seq, distinct, max_gap_ns."""
    lat_ns = o["first_ts_ns"] - o["t_rev_ns"]
    if o["first_ts_ns"] == 0 or lat_ns > c["timeout_ms"] * 1000000:
        return {"lat_ms": float(c["timeout_ms"]),
                "drops": c["camera_fps"] * c["hold_ms"] // 1000,
                "max_gap_ms": float(c["hold_ms"]), "timeout": 1}
    gaps = (o["last_seq"] - o["first_seq"] + 1) - o["distinct"]
    tail = (o["cam_end_seq"] - o["last_seq"]) - c["inflight_allow"]
    drops = max(gaps, 0) + max(tail, 0)
    return {"lat_ms": lat_ns / 1e6, "drops": drops,
            "max_gap_ms": o["max_gap_ns"] / 1e6, "timeout": 0}


def summarize(c, events, drop_budget):
    n = len(events)
    viol = sum(1 for e in events if e["lat_ms"] > c["deadline_ms"])
    tout = sum(e["timeout"] for e in events)
    passed = sum(1 for e in events
                 if e["lat_ms"] <= c["deadline_ms"] and e["drops"] <= drop_budget)
    rate = passed / n if n else 0.0
    ok = n > 0 and viol <= c["max_violations"] and rate >= c["min_pass_rate"]
    return {"runs": n, "violations": viol, "timeouts": tout, "pass_events": passed,
            "pass_rate": rate, "pass": 1 if ok else 0}


def stop_loss(rates, bar):
    return 1 if rates and all(r >= bar for r in rates) else 0


def percentile(values, p):
    """Nearest rank, identical to src/stats.c."""
    if not values:
        return 0.0
    s = sorted(values)
    rank = math.ceil(p * len(s) / 100.0 - 1e-9)
    return s[min(max(rank, 1), len(s)) - 1]
