from pathlib import Path
import copy
import json
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import runtime_coverage as coverage


class RuntimeCoverageTests(unittest.TestCase):
    def test_nearest_rank_and_sample_variance(self):
        result = coverage.distribution([8, 0, 4, 2])
        self.assertEqual((result["p50"], result["p95"], result["p99"]), (2, 8, 8))
        self.assertEqual(result["minimum"], 0)
        self.assertAlmostEqual(result["sample_variance"], 35 / 3)
        self.assertIsNone(coverage.distribution([0])["sample_stdev"])
        with self.assertRaisesRegex(ValueError, "Nonfinite"):
            coverage.distribution([True])

    def test_warmup_and_missing_metric_are_distinct(self):
        rows = [dict(warmup=True, operation="create", wall_ms=99, gpu_elapsed_ns=None),
                dict(warmup=False, operation="create", wall_ms=0, gpu_elapsed_ns=None),
                dict(warmup=False, operation="create", wall_ms=1, gpu_elapsed_ns=None)]
        stats = coverage.sample_statistics(rows, ("wall_ms", "gpu_elapsed_ns"), lambda row: row)
        self.assertEqual(stats["create", "wall_ms"]["n"], 2)
        self.assertEqual(stats["create", "wall_ms"]["p50"], 0)
        self.assertIsNone(stats["create", "gpu_elapsed_ns"])

    def test_mixed_metric_support_in_run_is_rejected(self):
        rows = [dict(warmup=False, operation="create", gpu_elapsed_ns=v) for v in (None, 2)]
        with self.assertRaisesRegex(ValueError, "inside a process"):
            coverage.sample_statistics(rows, ("gpu_elapsed_ns",), lambda row: row)

    def test_repetition_uses_process_p50_and_preserves_profile_boundaries(self):
        base = dict(archive="one", purpose="formal", framework="rmlui", count=100, profile="none")
        runs = [(dict(base, round=1), {("create", "wall_ms"): coverage.distribution([1, 2, 90])}, None),
                (dict(base, round=2), {("create", "wall_ms"): coverage.distribution([10, 11])}, None),
                (dict(base, round=1, profile="all"), {("create", "wall_ms"): coverage.distribution([80])}, None),
                (dict(base, round=1, archive="another"), {("create", "wall_ms"): coverage.distribution([70])}, None)]
        processes, series = coverage.series(runs)
        self.assertEqual(len(processes), 4)
        self.assertEqual(len(series), 3)
        self.assertEqual((series[0]["contributing_processes"], series[0]["measured_samples"], series[0]["p50"]), (2, 5, 2))
        self.assertEqual(series[0]["p95"], 10)

    def test_series_cannot_merge_unsupported_and_measured(self):
        run = dict(archive="test", purpose="formal", framework="rmlui", count=100, profile="gpu")
        with self.assertRaisesRegex(ValueError, "across repeated processes"):
            coverage.series([(dict(run, round=1), {("create", "gpu_elapsed_ns"): None},
                              {"status": "timer-query-unavailable"}),
                             (dict(run, round=2), {("create", "gpu_elapsed_ns"): coverage.distribution([1])}, None)])

    def test_path_escape_rejected_on_windows_and_posix(self):
        for name in ("../other.json", "D:/other.json", "C:other.json", "/other.json", "dir\\test.json"):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "relative"):
                coverage.relative_path(Path.cwd(), name)

    def test_changed_archive_bytes_rejected_and_untracked_ppm_excluded(self):
        spec = coverage.registration(coverage.FIXTURE)
        spec["archives"] = spec["archives"][:1]
        entry = spec["archives"][0]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            summary = root / entry["path"] / "summary.json"
            summary.parent.mkdir(parents=True)
            summary.write_text("{}", encoding="utf-8")
            (summary.parent / "ignored.ppm").write_bytes(b"scratch RGB")
            self.assertEqual(list(coverage.inventory(summary.parent)), ["summary.json"])
            config = root / "fixture.json"
            config.write_text(json.dumps(spec), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Pinned archive inventory differs"):
                coverage.run_catalog(config, root)

    def test_catalog_rejects_duplicate_archive_path(self):
        spec = coverage.registration(coverage.FIXTURE)
        extra = copy.deepcopy(spec["archives"][0])
        extra["id"] = "new-id"
        spec["archives"].append(extra)
        with tempfile.TemporaryDirectory() as directory:
            config = Path(directory) / "duplicate.json"
            config.write_text(json.dumps(spec), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "only appear once"):
                coverage.registration(config)

    def test_partial_idle_and_pilot_windows_are_kept_separate(self):
        key = dict(framework="rmlui", state="background")
        windows = [dict(**key, archive="formal", purpose="formal", status="verified-window", used_in_statistics=False),
                   dict(**key, archive="formal", purpose="formal", status="failed-window", used_in_statistics=False),
                   dict(**key, archive="formal", purpose="formal", status="not-observed", used_in_statistics=False),
                   dict(**key, archive="pilot", purpose="pilot", status="verified-window", used_in_statistics=True)]
        formal, pilot = coverage.idle_coverage(windows)
        self.assertEqual((formal["planned"], formal["verified"], formal["included"]), (3, 1, 0))
        self.assertEqual((formal["status"], pilot["status"]), ("partial", "complete"))
        self.assertEqual(pilot["included"], 1)

    def test_cli_rejects_tampered_output(self):
        summary = dict(status="passed", registered_processes=0, process_statistics_rows=0,
                       repeated_statistics_rows=0, idle_windows=0)
        files = {"summary.json": b'{"protected":true}\n'}
        with tempfile.TemporaryDirectory() as directory, patch.object(coverage, "output_files", return_value=(files, summary)):
            output = Path(directory) / "new-output"
            args = ["--output", str(output)]
            self.assertEqual(coverage.main(args), 0)
            self.assertEqual(coverage.main(args + ["--audit"]), 0)
            (output / "summary.json").write_bytes(b'{"protected":false}\n')
            with self.assertRaisesRegex(ValueError, "Coverage output differs"):
                coverage.main(args + ["--audit"])

    def test_preview_catalog_requires_pilot_scope_and_pinned_base(self):
        with tempfile.TemporaryDirectory() as directory:
            catalog = Path(directory) / "catalog.json"
            spec = json.loads(coverage.FIXTURE.read_text(encoding="utf-8"))
            spec["base_catalog_sha256"] = "0" * 64
            catalog.write_text(json.dumps(spec), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Pinned base coverage catalog differs"):
                coverage.registration(catalog)

            spec["base_catalog_sha256"] = coverage.runner.sha256(coverage.BASE_FIXTURE)
            spec["archives"][0]["purpose"] = "formal"
            catalog.write_text(json.dumps(spec), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Invalid archive purpose"):
                coverage.registration(catalog)

    def test_preview_rejects_duplicate_schedule_and_physical_claim(self):
        entry = coverage.registration(coverage.FIXTURE)["archives"][-1]
        directory = coverage.ROOT / entry["path"]
        summary = coverage.read(directory / "summary.json")
        duplicate = copy.deepcopy(summary)
        duplicate["jobs"][1] = duplicate["jobs"][0]
        with self.assertRaisesRegex(ValueError, "preview schedule differs"):
            coverage.replay_preview(entry, directory, duplicate)
        with self.assertRaisesRegex(ValueError, "Unexpected isolated preview scope"):
            coverage.replay_preview(entry, directory, {**summary, "input_to_display_ms": 0})

    def test_preview_recomputes_input_intervals_even_with_matching_summary_hash(self):
        entry = coverage.registration(coverage.FIXTURE)["archives"][-1]
        with tempfile.TemporaryDirectory() as directory:
            archive = Path(directory) / "archive"
            shutil.copytree(coverage.ROOT / entry["path"], archive)
            summary_path, audit_path = archive / "summary.json", archive / "audit.json"
            summary, audit = coverage.read(summary_path), coverage.read(audit_path)
            summary["jobs"][0]["input_intervals_ns"][0]["input_to_gdi_ns"] += 1
            summary_path.write_text(json.dumps(summary), encoding="utf-8")
            audit["artifacts_sha256"]["summary.json"] = coverage.runner.sha256(summary_path)
            audit_path.write_text(json.dumps(audit), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "preview input intervals differ"):
                coverage.replay_preview(entry, archive, summary)

    def test_registered_source_archives_replay_real_coverage(self):
        sources, rows, processes, windows, raw_stats, aggregates = coverage.run_catalog(coverage.FIXTURE)
        self.assertEqual((len(sources), sum(row["file_count"] for row in sources)), (10, 973))
        self.assertEqual((len(processes), len(raw_stats), len(aggregates), len(windows)), (320, 14036, 4708, 48))
        summary = {row["archive"]: row for row in rows}
        self.assertEqual(summary["r2-list"]["observations_used"], 36000)
        self.assertEqual(summary["r4-observer"]["observations_used"], 3840)
        self.assertEqual((summary["r3-idle"]["verified_idle_windows"], summary["r3-idle"]["planned_idle_windows"]), (5, 36))
        self.assertEqual(summary["r3-idle"]["observations_used"], 0)
        self.assertEqual(summary["r3-idle-pilot"]["observations_used"], 12)
        for archive in ("r4-isolated-gdi", "r4-isolated-input-gdi"):
            self.assertEqual((summary[archive]["observations_used"], summary[archive]["passed_processes"]), (48, 12))
            self.assertEqual(summary[archive]["purpose"], "pilot")
        isolated = [run for run, _, _ in processes if run["execution_path"] == "isolated-desktop"]
        self.assertEqual(len(isolated), 24)
        self.assertTrue(all(run["observation_unit"] == "paint-stages" and run["measured"] == 4 for run in isolated))
        inputs = [row for row in aggregates if row["metric"] == "input_to_gdi_ns"]
        self.assertEqual(len(inputs), 12)
        self.assertEqual(sum(row["measured_samples"] for row in inputs), 36)
        self.assertTrue(all(row["archive"] == "r4-isolated-input-gdi" and row["contributing_processes"] == 3
                            for row in inputs))
        for archive in ("r4-visible-gdi", "physical-input-to-display"):
            self.assertEqual(summary[archive]["status"], "pending-environment")
            self.assertIsNone(summary[archive]["observations_used"])


if __name__ == "__main__":
    unittest.main()
