"""Harness tests on the timing model: positive and negative controls.

The question these answer is "would the meter notice?": if the compositor
stalls past 2 s, if frames go missing mid-hold, or if the display restart
takes too long, the verdict must flip to FAIL. Model output only; see
sim/pipeline_sim.py.
"""
import json
import os
import subprocess
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "sim"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import pipeline_sim as ps  # noqa: E402
import rg_eval  # noqa: E402

RUNS = 60


def one(sid, model, mode="poll", seed=7, runs=RUNS):
    return ps.run([sid], runs, seed, model, mode, "test")["scenarios"][0]


class PositiveControl(unittest.TestCase):
    def test_healthy_path_is_perfect(self):
        for mode in ("poll", "pulse"):
            sc = one("F0_baseline", ps.HEALTHY, mode)
            self.assertEqual(sc["verdict"], "PASS", mode)
            self.assertEqual(max(sc["samples_drops"]), 0, mode)
            # rvc wake <= 2 ms + vsync <= 16.7 ms
            self.assertLess(sc["latency_ms"]["max"], 2.0 + ps.VSYNC_T + 0.5, mode)

    def test_pulse_wakes_no_later_than_poll(self):
        poll = one("F0_baseline", ps.HEALTHY, "poll", seed=11, runs=200)
        pulse = one("F0_baseline", ps.HEALTHY, "pulse", seed=11, runs=200)
        self.assertLessEqual(pulse["latency_ms"]["mean"], poll["latency_ms"]["mean"])


class NegativeControl(unittest.TestCase):
    def test_compositor_stalled_past_deadline_is_caught(self):
        m = {"name": "rvc stalled 0-2500 ms", "stalls": {"F3b_cpu_storm_hiprio": [(0.0, 2500.0)]}}
        sc = one("F3b_cpu_storm_hiprio", m)
        self.assertEqual(sc["verdict"], "FAIL")
        self.assertEqual(sc["deadline_violations"], RUNS)
        self.assertEqual(sc["timeouts"], 0)
        self.assertGreater(min(sc["samples_latency_ms"]), 2000.0)

    def test_no_frame_within_timeout_is_a_timeout(self):
        m = {"name": "rvc stalled 0-4500 ms", "stalls": {"F1_ivi_crash": [(0.0, 4500.0)]}}
        sc = one("F1_ivi_crash", m)
        self.assertEqual(sc["timeouts"], RUNS)
        self.assertEqual(set(sc["samples_drops"]), {30})

    def test_stall_inside_hold_counts_drops(self):
        m = {"name": "rvc stalled 300-400 ms", "stalls": {"F3a_cpu_storm": [(300.0, 400.0)]}}
        sc = one("F3a_cpu_storm", m)
        self.assertEqual(sc["verdict"], "FAIL")              # budget 0
        self.assertEqual(sc["deadline_violations"], 0)       # deadline itself is met
        # a 100 ms stall covers 3 or 4 camera frames; the newest is shown after
        # the stall, so 2 or 3 are lost (the day-1 formula reported 1 or 2)
        self.assertTrue(all(2 <= d <= 3 for d in sc["samples_drops"]), sc["samples_drops"])
        self.assertTrue(all(g >= 100.0 for g in sc["samples_max_gap_ms"]))

    def test_slow_display_restart_exceeds_budget(self):
        fast = one("F4_display_restart", dict(ps.HEALTHY, restart_ms=300.0))
        slow = one("F4_display_restart", dict(ps.HEALTHY, restart_ms=900.0))
        self.assertEqual(fast["verdict"], "PASS")
        self.assertLessEqual(max(fast["samples_drops"]), 15)
        self.assertEqual(slow["verdict"], "FAIL")
        self.assertGreater(max(slow["samples_drops"]), 15)


class Reproducibility(unittest.TestCase):
    def test_same_seed_same_result(self):
        a = ps.run(["F4_display_restart"], 30, 5, ps.HEALTHY, "poll", "a")
        b = ps.run(["F4_display_restart"], 30, 5, ps.HEALTHY, "poll", "b")
        self.assertEqual(a["scenarios"], b["scenarios"])

    def test_fault_schedule_matches_c_rng(self):
        # F4 only: bench calls rnd(-200, 500) once per event, nothing else
        g, want = rg_eval.Rng(20261107), []
        for _ in range(8):
            want.append(g.range(-200, 500))
        with open(os.path.join(ROOT, "tests", "vectors.json"), encoding="utf-8") as f:
            vec = json.load(f)["rng"][1]
        self.assertEqual(want, vec["want"])


class EndToEnd(unittest.TestCase):
    def test_model_results_pass_the_checker(self):
        out = os.path.join(ROOT, "build", "test-model-results.json")
        subprocess.check_call([sys.executable, os.path.join(ROOT, "sim", "pipeline_sim.py"),
                               "--runs", "20", "--out", out], stdout=subprocess.DEVNULL)
        rc = subprocess.call([sys.executable, os.path.join(ROOT, "tools", "check_results.py"), out],
                             stdout=subprocess.DEVNULL)
        self.assertEqual(rc, 0)
        with open(out, encoding="utf-8") as f:
            self.assertIn("MODEL OUTPUT", json.load(f)["data_notice"])

    def test_checker_self_test(self):
        rc = subprocess.call([sys.executable, os.path.join(ROOT, "tools", "check_results.py"),
                              "--self-test"], stdout=subprocess.DEVNULL)
        self.assertEqual(rc, 0)


if __name__ == "__main__":
    unittest.main()
