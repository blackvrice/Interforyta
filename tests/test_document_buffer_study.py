import copy
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import document_buffer_study as study


def row(candidate, size, seed, factor=1, peak=None):
    return {
        "candidate": candidate, "size_bytes": size * study.MIB, "seed": seed,
        "status": "pass", "trace_fingerprint": size * seed,
        "final_fingerprint": size + seed, "init_ns": 100,
        "oracle": {"checkpoints": 3, "edit_probes": 352, "timed_reads": 256,
                   "exact_bytes": 3 * size * study.MIB},
        "memory": {
            "document_live_bytes": size * study.MIB, "history_live_bytes": 100,
            "combined_peak_bytes": peak if peak is not None else size * study.MIB + 100,
            "retired_bytes": 0,
        },
        "structure": {"elements": 1, "depth": 1},
        "latency_ns": {op: {"count": count, "p50": factor * 10, "p95": factor * 10,
                            "p99": factor * 10, "samples": [factor * 10] * count}
                       for op, count in study.COUNTS.items()},
    }


def matrix():
    return [row(c, s, seed, factor=1 if c == "rope" else 2)
            for c in study.CANDIDATES for s in study.SIZES for seed in study.SEEDS]


class Contracts(unittest.TestCase):
    def test_nearest_rank(self):
        self.assertEqual(study.nearest_rank([20, 10, 40, 30], 50), 20)
        self.assertEqual(study.nearest_rank(list(range(1, 101)), 95), 95)

    def test_raw_receipt_validation(self):
        r = row("flat", 1, study.SEEDS[0])
        study.validate(r, "flat", 1, study.SEEDS[0])
        r["latency_ns"]["read"]["p99"] = 99
        with self.assertRaises(ValueError):
            study.validate(r, "flat", 1, study.SEEDS[0])

    def test_incomplete_and_different_trace(self):
        rows = matrix()
        with self.assertRaises(ValueError):
            study.summarize(rows[:-1], "first")
        rows[0]["trace_fingerprint"] += 1
        with self.assertRaises(ValueError):
            study.summarize(rows, "first")

    def test_selection_and_resource_gate(self):
        rows = matrix()
        summary = study.summarize(rows, "first")
        self.assertEqual(study.select([summary])["selected"], "rope")
        second = copy.deepcopy(summary)
        second["platform"] = "second"
        second["trace_identities"]["1:305419896"][0] += 1
        with self.assertRaises(ValueError):
            study.select([summary, second])
        for r in rows:
            if r["candidate"] == "rope":
                r["memory"]["combined_peak_bytes"] = 7 * r["size_bytes"]
        rejected = study.summarize(rows, "first")
        self.assertFalse(rejected["candidates"]["rope"]["eligible"])
        self.assertNotEqual(study.select([rejected])["selected"], "rope")


if __name__ == "__main__":
    unittest.main()
