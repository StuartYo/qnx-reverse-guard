"""Python side of the shared vectors, plus hand-worked expectations.

Run: python -m unittest discover -s tests -v   (from the repo root)
"""
import json
import os
import subprocess
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import rg_eval  # noqa: E402


def load():
    with open(os.path.join(ROOT, "tests", "vectors.json"), encoding="utf-8") as f:
        return json.load(f)


class VectorsTest(unittest.TestCase):
    def test_vectors_file_is_current(self):
        rc = subprocess.call([sys.executable, os.path.join(ROOT, "tools", "gen_vectors.py"),
                              "--check"])
        self.assertEqual(rc, 0, "run python tools/gen_vectors.py")

    def test_mirror_matches_vectors(self):
        doc = load()
        c = doc["cfg"]
        for e in doc["events"]:
            got = rg_eval.eval_event(c, e["obs"])
            for k, v in e["want"].items():
                self.assertAlmostEqual(got[k], v, places=6, msg=f"{e['name']}: {k}")
        for s in doc["summaries"]:
            evs = [rg_eval.eval_event(c, doc["events"][i]["obs"]) for i in s["events"]]
            got = rg_eval.summarize(c, evs, s["budget"])
            for k, v in s["want"].items():
                self.assertAlmostEqual(got[k], v, places=6, msg=f"{s['name']}: {k}")


class HandWorkedTest(unittest.TestCase):
    """Numbers worked out by hand, independent of the mirror."""

    def setUp(self):
        self.doc = load()
        self.ev = {e["name"]: e["want"] for e in self.doc["events"]}
        self.sum = {s["name"]: s["want"] for s in self.doc["summaries"]}

    def test_drop_arithmetic(self):
        # 100..128 shown = 29 frames, 129 may still be in flight -> 0
        self.assertEqual(self.ev["healthy 30 fps, newest frame in flight"]["drops"], 0)
        self.assertEqual(self.ev["healthy, every frame shown"]["drops"], 0)
        # 100..130 = 31 frames, 29 shown -> 2
        self.assertEqual(self.ev["two frames dropped"]["drops"], 2)
        # 100..128 = 29 frames, 20 shown -> 9
        self.assertEqual(self.ev["display restart, 9 frames lost"]["drops"], 9)
        self.assertEqual(self.ev["display restart, 16 frames lost"]["drops"], 16)
        # the day-1 formula reported 0 here: (130-100+1)-1 = 30 expected, 30 shown
        self.assertEqual(self.ev["one mid-hold drop, last frame shown"]["drops"], 1)
        # 129 may be in flight, 130 is a drop
        self.assertEqual(self.ev["two frames newer than the last shown"]["drops"], 1)
        self.assertEqual(self.sum["single hidden drop now fails budget 0"]["pass"], 0)

    def test_deadline_boundary(self):
        # FMVSS 111 says "within 2.0 seconds": exactly 2000 ms passes, 2000.001 does not
        self.assertEqual(self.sum["boundary 2000 ms passes"]["pass"], 1)
        self.assertEqual(self.sum["deadline violation fails scenario"]["violations"], 1)

    def test_no_frame_is_worst_case(self):
        for name in ("no frame at all", "frame after the 4000 ms timeout"):
            w = self.ev[name]
            self.assertEqual((w["lat_ms"], w["drops"], w["timeout"]), (4000.0, 30, 1))

    def test_rng_is_c_rand_compatible(self):
        # glibc-style LCG: first value for seed 1 is 16838 -> 100 + 16838 % 501 = 405
        self.assertEqual(self.doc["rng"][0]["want"][0], 405)
        offsets = self.doc["rng"][1]["want"]
        self.assertTrue(all(-200 <= x <= 500 for x in offsets))

    def test_stop_loss(self):
        self.assertEqual([s["want"] for s in self.doc["stop_loss"]], [1, 0, 0])


if __name__ == "__main__":
    unittest.main()
