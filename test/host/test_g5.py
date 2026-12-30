#!/usr/bin/env python3
"""Tests of scripts/g5.py: the judgement of G5 (D-356)."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
import g5  # noqa: E402


def boot(median, total=10.0, client=100.0):
    return {"fase": {"median": median, "total": total, "client": client}}


def series(after, control2=1.0, before=1.0):
    return {"antes": [boot(before)] * 3, "despues": [boot(x) for x in after],
            "control1": [boot(1.0)] * 3, "control2": [boot(control2)] * 3}


class Judge(unittest.TestCase):
    def verdict(self, boots):
        return g5.judge(boots)[0][-1]

    def test_limit(self):
        self.assertEqual(self.verdict(series([1.05] * 3)), "bien")
        self.assertEqual(self.verdict(series([1.051] * 3)), "peor")
        self.assertEqual(self.verdict(series([0.5] * 3)), "bien")

    def test_median_of_the_boots(self):
        self.assertEqual(self.verdict(series([1.0, 1.0, 9.0])), "bien")
        self.assertEqual(self.verdict(series([1.0, 1.1, 1.1])), "peor")

    def test_noise_leaves_it_inconclusive(self):
        for control2 in (1.06, 0.94):
            for after in (1.0, 2.0):
                self.assertEqual(self.verdict(series([after] * 3, control2)), "inconclusa")

    def test_the_three_quantities(self):
        b = series([1.0] * 3)
        b["despues"] = [boot(1.0, client=106.0)] * 3
        self.assertEqual([r[-1] for r in g5.judge(b)], ["bien", "bien", "peor"])

    def test_phase_without_client(self):
        b = {k: [{"fase": {"median": 1.0, "total": 1.0, "client": None}}] for k in g5.KINDS}
        self.assertEqual(len(g5.judge(b)), 2)

    def test_incomplete(self):
        b = series([1.0] * 3)
        b["control2"] = b["control2"][:2]
        self.assertRaises(ValueError, g5.judge, b)
        self.assertRaises(ValueError, g5.judge, {k: [] for k in g5.KINDS})


if __name__ == "__main__":
    unittest.main()
