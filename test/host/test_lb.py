"""Host tests of the calculation of the baseline (scripts/lb.py; Spec SB, 3.3,
3.4 and section 5, «Tests in the host»)."""

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))

import lb  # noqa: E402


class Delays(unittest.TestCase):
    def test_on_time(self):
        self.assertEqual(lb.delays([(1, 20, 23), (2, 40, 41)], 0, 20), [(20, 3), (40, 1)])

    def test_late_end_covers_starts(self):
        # An operation of start 1 that ends at 115 covers 40, 60, 80 and 100; start 6 has its own record.
        got = lb.delays([(1, 20, 115), (6, 120, 121)], 0, 20)
        self.assertEqual(got, [(20, 95), (40, 75), (60, 55), (80, 35), (100, 15), (120, 1)])

    def test_end_at_the_instant_of_a_start(self):
        # A start whose instant is the end of the operation had come: delay 0.
        self.assertEqual(lb.delays([(1, 20, 40), (3, 60, 60)], 0, 20), [(20, 20), (40, 0), (60, 0)])

    def test_a_start_with_its_own_record_is_not_counted_twice(self):
        self.assertEqual(lb.delays([(1, 20, 41), (2, 41, 43)], 0, 20), [(20, 21), (40, 3)])

    def test_early_end_is_kept(self):
        self.assertEqual(lb.delays([(1, 5, 19)], 0, 20), [(20, -1)])

    def test_large_values(self):
        base = (1 << 63) + 7
        self.assertEqual(lb.delays([(1, base, base + 25)], base, 20), [(base + 20, 5)])


class Percentiles(unittest.TestCase):
    def test_nearest_rank(self):
        v = list(range(1, 101))
        self.assertEqual([lb.percentile(v, p) for p in (0, 1, 50, 95, 100)], [1, 1, 50, 95, 100])
        self.assertEqual(lb.percentile(range(1, 201), 95), 190)
        self.assertEqual(lb.percentile([3], 95), 3)
        self.assertEqual(lb.percentile([2, 1], 50), 1)

    def test_nothing(self):
        self.assertRaises(ValueError, lb.percentile, [], 95)


class Stop(unittest.TestCase):
    def test_literal(self):
        self.assertEqual(lb.literal_stops([(0, 500), (600, 900)], [650]), [(0, 500)])
        # A stamp at an end of the gap is not inside it.
        self.assertEqual(lb.literal_stops([(0, 500)], [0, 500]), [(0, 500)])

    def test_candidates(self):
        self.assertEqual(lb.stop_candidates([400, 0, 10, 401], 155), [(10, 400)])
        self.assertEqual(lb.stop_candidates([0, 155], 155), [])

    def test_segments(self):
        self.assertEqual(lb.segments(0, 25, 10), [(0, 10), (10, 20), (20, 25)])
        pieces = lb.segments(0, 40, 10)
        self.assertEqual(lb.without((0, 40), pieces, (15, 25)), [(0, 10), (30, 40)])
        # A stop that begins at the end of a segment does not touch it.
        self.assertEqual(lb.without((0, 40), pieces, (10, 11)), [(0, 10), (20, 30), (30, 40)])
        self.assertEqual(lb.without((0, 40), pieces, None), pieces)


class Counter(unittest.TestCase):
    def test_rate(self):
        buckets = [(0, 10, 100), (10, 30, 100)]
        self.assertEqual(lb.counter_rate(buckets, [(0, 10)]), 10)
        self.assertEqual(lb.counter_rate(buckets, [(5, 20)]), (50 + 50) / 15)
        self.assertEqual(lb.counter_rate(buckets, [(30, 40)]), 0)
        self.assertIsNone(lb.counter_rate(buckets, []))

    def test_unfold(self):
        span = 1 << 42
        for v in (0, 1024, span - 1024, span, 3 * span + 2048):
            k = (v >> 10) & 0xFFFFFFFF
            for near in (max(0, v - span // 3), v, v + span // 3):
                self.assertEqual(lb.unfold(k, near), v)


def stamp(t, service, **parts):
    s = dict.fromkeys(("wait", "copy", "flush", "read", "written", "gap_at", "gap"), 0)
    s.update({"in": t, "service": service, "label": 0x904, "who": 0x2010003}, **parts)
    return s


class Join(unittest.TestCase):
    def test_parts_add_up(self):
        r = lb.join_call(("w", 32768, 100, 200), [stamp(110, 30, wait=5, copy=20, flush=1, written=9),
                                                  stamp(145, 40, copy=30, written=8)], 2)
        self.assertEqual({k: r[k] for k in ("total", "queue", "service", "between", "return", "rest", "written")},
                         {"total": 100, "queue": 10, "service": 70, "between": 5, "return": 15, "rest": 14, "written": 17})
        self.assertEqual(r["queue"] + r["service"] + r["between"] + r["return"], r["total"])

    def test_refused(self):
        with self.assertRaises(lb.BadRun):
            lb.join_call(("w", 1, 100, 200), [stamp(110, 30)], 2)
        with self.assertRaises(lb.BadRun):   # the parts take more than the service
            lb.join_call(("w", 1, 100, 200), [stamp(110, 30, copy=31)], 1)
        with self.assertRaises(lb.BadRun):   # the request arrives before it is sent
            lb.join_call(("w", 1, 100, 200), [stamp(99, 30)], 1)


class Verdict(unittest.TestCase):
    def test_rule(self):
        five = [3.0, 3.1, 3.2, 3.3, 3.4]
        self.assertEqual(lb.verdict(10, 5.0, five), "confirmed")
        self.assertIn("without load", lb.verdict(10, 5.01, five))
        self.assertIn("between boots", lb.verdict(10, 1, [3.0, 3.1, 3.2, 3.3, 4.01]))
        self.assertEqual(lb.verdict(10, None, five), "confirmed")
        self.assertIn("not decided", lb.verdict(10, 1, five[:4]))
        # Being far over or under the limit is not a reason to change it.
        self.assertEqual(lb.verdict(10, 1, [300.0] * 5), "confirmed")

    def test_goals_take_the_difference_without_load(self):
        def boot(idle, loaded):
            return {"phases": {"reposo": {"delay_ms": {"p95": idle}}, "escritura": {"delay_ms": {"p95": loaded}}}}
        far = [1000.0, 1400.0, 1200.0, 1100.0, 900.0]
        pipe = lb.goals("t", [boot(1.0, x) for x in far])
        self.assertEqual([r[0:4] for r in pipe], [("G1", "escritura", "port", 10), ("G1", "escritura", "DMA", 2)])
        self.assertEqual([r[-1] for r in pipe], ["confirmed", "confirmed"])
        self.assertEqual(pipe[0][5], far)
        # The sleep: only its first condition does not apply, and its load value is the additional delay.
        sleep = lb.goals("s", [boot(9.0, x) for x in far])
        self.assertEqual([r[-1] for r in sleep], ["confirmed", "confirmed"])
        self.assertEqual(sleep[0][5], [x - 9.0 for x in far])
        moving = lb.goals("s", [boot(i, 1000.0) for i in (1.0, 1.1, 1.2, 1.3, 1.5)])
        self.assertEqual(moving[0][-1], "confirmed")
        self.assertIn("between boots", moving[1][-1])


HZ = 1_000_000   # cycles are µs


def synthetic(config="B", stop=None, inside_request=False, lost=0, sample=b"n", drop=False):
    """COM2 of lbm: 6 s idle, then one first write, two writes of 16 384 bytes and one read. stop
    is (start, length) in µs: nobody reads the counter in it, except the probe, whose wait ends inside."""
    out = [f"time: tsc hz={HZ}", "LB inicio", f"LB C inicio base=1000 hz={HZ}"]
    a, b = (stop[0], stop[0] + stop[1]) if stop else (-1, -1)
    t, rows, gaps = 1000, [], []
    busy = [(6_100_000, 6_200_000), (7_300_000, 7_500_000), (7_500_100, 7_700_000), (8_800_000, 8_850_000)]
    while t < 10_000_000:
        n = t + 100_000
        for x, y in busy + ([(a, b)] if stop else []):
            if x <= n <= y:
                n = y + 10
        if stop and t < a < n:
            gaps.append((a - 5, b + 15))
        elif n - t > 255_000:
            gaps.append((t + 99_000, n))
        rows.append((n, 1000))
        t = n
    out += [f"LB C {e:x} {c:x}" for e, c in rows] + [f"LB G {x:x} {y - x:x}" for x, y in gaps]
    out.append(f"LB C fin n={len(rows)} perdidos={lost} huecos={len(gaps)} huecos_perdidos=0")
    load = [("i", 0, 2000, 6_002_000), ("p", 16384, *busy[0]), ("w", 16384, *busy[1]), ("w", 16384, *busy[2]),
            ("r", 16384, *busy[3])]
    out += [f"LB L {ord(o):x} {n:x} {x:x} {y:x}" for o, n, x, y in load] + [f"LB L fin n={len(load)} perdidos=0"]
    probe = [(i, i * 20_000 + 500, i * 20_000 + 700) for i in range(1, 300)
             if not (stop and a < i * 20_000 + 700 and i * 20_000 + 500 < b)]
    if stop and not inside_request:
        probe.append((a // 20_000 + 1, b + 3, b + 5))   # the probe runs before the counter
        probe.sort()
    out += [f"LB P inicio sonda={sample.decode()} base=0 hz={HZ} periodo_us=20000"]
    out += [f"LB P {i:x} {x:x} {y:x}" for i, x, y in probe] + [f"LB P fin n={len(probe)} perdidos=0"]
    stamps = []
    for o, _, x, y in load[1:]:
        gap_at, gap = 10, 700
        if stop and x < a < y:
            gap_at, gap = a - x - 10, b - a
        r, w = (32, 0) if o == "r" else (0, 67)
        stamps.append((0x903 if o == "r" else 0x904, 0x2010003, x + 10, y - x - 30, 100, 200, 300, r, w, gap_at, gap))
    out += ["files: sello " + " ".join(f"{v:x}" for v in s) for s in (stamps[:-1] if drop else stamps)]
    out += [f"files: sellos fin n={len(stamps)} perdidos=0", f"LB OK {config}", ""]
    return "\n".join(out)


class OneBoot(unittest.TestCase):
    def boot(self, **kw):
        config = kw.get("config", "B")
        return lb.Boot(synthetic(**kw), "", "lbm", config)

    def test_clean(self):
        b = self.boot(sample=b"q")
        self.assertIsNone(b.stop)
        self.assertEqual(b.silent, [])
        s = b.summary(False)
        self.assertEqual(s["calls"]["escritura"]["sectors"], [[0, 67, 2]])
        self.assertAlmostEqual(s["phases"]["reposo"]["counter"], 1)
        self.assertLess(s["phases"]["escritura"]["counter"], 0.6)
        self.assertEqual(s, b.summary(True))

    def test_stop_while_idle(self):
        b = self.boot(stop=(3_000_300, 505_000))
        self.assertEqual(b.literal, [])   # the probe leaves its stamp before the counter reads again
        self.assertEqual(b.stop, (3_000_300 - 5, 3_505_300 + 3))
        self.assertLess(b.summary(True)["phases"]["reposo"]["segments"], b.summary(False)["phases"]["reposo"]["segments"])
        self.assertEqual(sum(r["removed"] for r in b.table_of_segments()), 1)

    def test_stop_inside_a_request(self):
        # The driver was silent too: its longest interval is the stop.
        b = self.boot(stop=(7_310_000, 180_000), inside_request=True)
        self.assertEqual(b.stop, (7_310_000, 7_490_000))

    def test_long_request_is_not_a_stop(self):
        # 199 ms inside files with readings of the driver.
        self.assertEqual(self.boot().silent, [])

    def test_never_in_a(self):
        b = self.boot(config="A", stop=(3_000_300, 505_000))
        self.assertEqual(len(b.silent), 1)
        self.assertIsNone(b.stop)

    def test_refused(self):
        for kw in ({"lost": 1}, {"drop": True}):
            with self.assertRaises(lb.BadRun):
                self.boot(**kw)
        with self.assertRaises(lb.BadRun):
            lb.Boot(synthetic().replace("LB OK B", ""), "", "lbm", "B")
        with self.assertRaises(lb.BadRun):
            lb.Boot(synthetic() + "LB FALLA carga write 3\n", "", "lbm", "B")

    def test_folder(self):
        with tempfile.TemporaryDirectory() as d:
            for k in range(1, 6):
                Path(d, f"serial-{k}.log").write_text(synthetic(stop=(3_000_300, 505_000) if k == 2 else None))
            data, lines, rc = lb.summarize("B", "lbm", Path(d))
            self.assertEqual(rc, 0)
            self.assertEqual([b["stop_ms"] is not None for b in data["boots"]], [False, True, False, False, False])
            self.assertEqual({g[0] for g in data["goals"]}, {"G3", "G4"})
            self.assertTrue(any("without the segments" in x for x in lines))
            json.dumps(data)
            Path(d, "serial-3.log").write_text("cut")
            self.assertEqual(lb.summarize("B", "lbm", Path(d))[2], 1)


class Criterion2(unittest.TestCase):
    def test_ratio(self):
        with tempfile.TemporaryDirectory() as d:
            files = []
            for k, m in enumerate((100, 102, 101, 103)):
                files.append(Path(d, f"{k}.json"))
                files[-1].write_text(json.dumps({"crea": {"median": m}}))
            (name, a, b, ratio, boots), = lb.disturbance(files[:2], files[2:])
            self.assertEqual((name, a, b), ("crea", 101, 102))
            self.assertAlmostEqual(ratio, 102 / 101)
            self.assertAlmostEqual(boots, 2 / 101)


if __name__ == "__main__":
    unittest.main()
