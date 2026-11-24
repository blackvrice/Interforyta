import contextlib
import hashlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import sdk_snapshot as sdk
import run_experiment as runner
import fixture_codegen as fixture
import verify_settings as settings
import verify_dashboard as dashboard
import verify_editor as editor
import verify_sdk_renderer as sdk_renderer
import editor_assets


class WorkspaceTest(unittest.TestCase):
    def setUp(self):
        (ROOT / "out").mkdir(exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(prefix="research-test-", dir=ROOT / "out")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)


class SnapshotTests(WorkspaceTest):
    def setUp(self):
        super().setUp()
        self.payload = {"CMakeLists.txt": b"project(FakeSDK)", "src/Device.cpp": b"// original\n"}
        self.files = {k: hashlib.sha256(v).hexdigest() for k, v in self.payload.items()}
        self.dependency = {"commit": "1" * 40, "snapshot_manifest_sha256": sdk.manifest_digest(self.files)}
        self.destination = self.root / ".deps/sdk"

    def archive(self, payload=None):
        stream = io.BytesIO()
        with zipfile.ZipFile(stream, "w") as z:
            for name, data in (self.payload if payload is None else payload).items():
                z.writestr(name, data)
        return stream.getvalue()

    def export(self, *, archive=None, ref=None, commit=None):
        source = self.root / "readonly-sdk"
        source.mkdir(exist_ok=True)
        marker = source / "keep.txt"
        marker.write_text("preserve")
        with patch.object(sdk, "git_output", side_effect=[((commit or "1" * 40) + "\n").encode(), self.archive() if archive is None else archive]):
            result = sdk.export_snapshot(source, self.destination, self.root, self.dependency, ref=ref)
        self.assertEqual(marker.read_text(), "preserve")
        self.assertEqual(list(source.iterdir()), [marker])
        return result

    def test_stable_export_preserves_source_and_verifies(self):
        result = self.export()
        self.assertEqual(result, sdk.verify_snapshot(self.destination, self.dependency))
        self.assertEqual(len(result["files"]), 2)

    def test_stable_export_uses_pinned_line_endings_with_lf_git_config(self):
        source = self.root / "sdk-checkout"
        source.mkdir()
        sdk.git_output(source, "init", "--quiet")
        sdk.git_output(source, "config", "core.autocrlf", "false")
        sdk.git_output(source, "config", "core.eol", "lf")
        for path in ("CMakeLists.txt", "LICENSE", "cmake/pkg.cmake", "include/Device.hpp", "src/Device.cpp"):
            file = source / path
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(b"fixture\n")
        sdk.git_output(source, "add", "--", ".")
        sdk.git_output(source, "-c", "user.name=Snapshot Test", "-c", "user.email=snapshot@example.invalid",
                       "-c", "commit.gpgsign=false", "commit", "--quiet", "-m", "LF fixture")
        commit = sdk.git_output(source, "rev-parse", "HEAD").decode("ascii").strip()
        crlf = hashlib.sha256(b"fixture\r\n").hexdigest()
        expected = {path.relative_to(source).as_posix(): crlf
                    for path in source.rglob("*") if path.is_file() and ".git" not in path.parts}
        dependency = {"commit": commit, "snapshot_manifest_sha256": sdk.manifest_digest(expected)}
        receipt = sdk.export_snapshot(source, self.destination, self.root, dependency)
        self.assertEqual(receipt["files"], expected)
        self.assertEqual((source / "src/Device.cpp").read_bytes(), b"fixture\n")
        self.assertEqual(sdk.git_output(source, "config", "core.autocrlf").strip(), b"false")

    def pending_snapshot(self):
        staging = self.root / "pending"
        staging.mkdir()
        (staging / "payload").write_text("preserve")
        return staging, self.root / "published"

    @staticmethod
    def windows_denial():
        error = PermissionError("temporary directory handle contention")
        error.winerror = 5
        return error

    def test_windows_publish_contention_recovers(self):
        staging, destination = self.pending_snapshot()
        rename = Path.rename
        attempts = []
        def subject(path, target):
            attempts.append(target)
            if len(attempts) == 1:
                raise self.windows_denial()
            return rename(path, target)
        with patch.object(Path, "rename", autospec=True, side_effect=subject), patch.object(sdk.time, "sleep") as wait:
            sdk.publish_snapshot(staging, destination)
        self.assertEqual((destination / "payload").read_text(), "preserve")
        self.assertEqual(len(attempts), 2)
        wait.assert_called_once_with(0.05)

    def test_persistent_windows_denial_is_bounded(self):
        staging, destination = self.pending_snapshot()
        with patch.object(Path, "rename", side_effect=self.windows_denial()) as rename, patch.object(sdk.time, "sleep") as wait:
            with self.assertRaises(PermissionError):
                sdk.publish_snapshot(staging, destination)
        self.assertEqual(rename.call_count, 5)
        self.assertEqual(wait.call_count, 4)
        self.assertEqual((staging / "payload").read_text(), "preserve")
        self.assertFalse(destination.exists())

    def test_publish_retry_never_overwrites_new_destination(self):
        staging, destination = self.pending_snapshot()
        def subject(*unused):
            destination.mkdir()
            (destination / "keep").write_text("keep")
            raise self.windows_denial()
        with patch.object(Path, "rename", side_effect=subject), patch.object(sdk.time, "sleep"):
            with self.assertRaisesRegex(ValueError, "appeared"):
                sdk.publish_snapshot(staging, destination)
        self.assertEqual((destination / "keep").read_text(), "keep")
        self.assertEqual((staging / "payload").read_text(), "preserve")

    def test_other_permission_failure_is_not_retried(self):
        staging, destination = self.pending_snapshot()
        with patch.object(Path, "rename", side_effect=PermissionError("permanent")), patch.object(sdk.time, "sleep") as wait:
            with self.assertRaises(PermissionError):
                sdk.publish_snapshot(staging, destination)
        wait.assert_not_called()

    def test_modified_source_is_rejected(self):
        self.export()
        (self.destination / "src/Device.cpp").write_text("// changed")
        with self.assertRaisesRegex(ValueError, "changed=.*Device.cpp"):
            sdk.verify_snapshot(self.destination, self.dependency)

    def test_deleted_source_is_rejected(self):
        self.export()
        (self.destination / "src/Device.cpp").unlink()
        with self.assertRaisesRegex(ValueError, "missing=.*Device.cpp"):
            sdk.verify_snapshot(self.destination, self.dependency)

    def test_extra_source_is_rejected(self):
        self.export()
        (self.destination / "src/Unexpected.cpp").write_text("// extra")
        with self.assertRaisesRegex(ValueError, "extra=.*Unexpected.cpp"):
            sdk.verify_snapshot(self.destination, self.dependency)

    def test_rewritten_receipt_cannot_override_stable_lock(self):
        self.export()
        (self.destination / "src/Device.cpp").write_text("// changed")
        path = self.destination / sdk.RECEIPT
        receipt = json.loads(path.read_text())
        receipt["files"] = sdk.directory_manifest(self.destination)
        receipt["manifest_sha256"] = sdk.manifest_digest(receipt["files"])
        path.write_text(json.dumps(receipt))
        with self.assertRaisesRegex(ValueError, "stable lock"):
            sdk.verify_snapshot(self.destination, self.dependency)

    def test_wrong_commit_and_mode_are_rejected(self):
        self.export()
        path = self.destination / sdk.RECEIPT
        receipt = json.loads(path.read_text())
        receipt["commit"] = "2" * 40
        path.write_text(json.dumps(receipt))
        with self.assertRaisesRegex(ValueError, "commit differs"):
            sdk.verify_snapshot(self.destination, self.dependency)
        with self.assertRaisesRegex(ValueError, "mode explicit-compatibility"):
            sdk.verify_snapshot(self.destination, self.dependency, compatibility=True)

    def test_compatibility_requires_explicit_mode(self):
        result = self.export(ref="latest-test", commit="2" * 40)
        self.assertEqual(sdk.verify_snapshot(self.destination, self.dependency, compatibility=True)["commit"], result["commit"])
        with self.assertRaisesRegex(ValueError, "mode stable"):
            sdk.verify_snapshot(self.destination, self.dependency)

    def test_nonempty_destination_is_never_overwritten(self):
        self.destination.mkdir(parents=True)
        (self.destination / "keep.txt").write_text("keep")
        with self.assertRaisesRegex(ValueError, "must be empty"):
            self.export()
        self.assertEqual((self.destination / "keep.txt").read_text(), "keep")

    def test_bad_archive_preserves_empty_destination_and_cleans_staging(self):
        self.destination.mkdir(parents=True)
        with self.assertRaises(zipfile.BadZipFile):
            self.export(archive=b"not a zip")
        self.assertEqual(list(self.destination.iterdir()), [])
        self.assertEqual(list(self.destination.parent.glob(".sdk-export-*")), [])

    def test_unexpected_archive_content_never_reaches_destination(self):
        with self.assertRaisesRegex(ValueError, "stable lock"):
            self.export(archive=self.archive({"src/Other.cpp": b"bad"}))
        self.assertFalse(self.destination.exists())

    def test_archive_path_traversal_is_rejected(self):
        for name in ("../escape.cpp", "/escape.cpp", "C:/escape.cpp"):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "Invalid snapshot path"):
                self.export(archive=self.archive({name: b"bad"}))
        self.assertFalse((self.root / "escape.cpp").exists())
        # Python's ZipInfo normalizes backslashes when constructing archives on Windows.
        with self.assertRaisesRegex(ValueError, "Invalid snapshot path"):
            sdk.safe_name("src\\escape.cpp")

    def test_export_cannot_target_source_tree(self):
        self.destination = self.root / "include/new"
        with self.assertRaisesRegex(ValueError, "below GraphicsUI"):
            self.export()

    def test_export_cannot_create_files_inside_sdk_checkout(self):
        source = self.root / ".deps/readonly-sdk"
        source.mkdir(parents=True)
        with self.assertRaisesRegex(ValueError, "must not overlap"):
            sdk.export_snapshot(source, source / "new-export", self.root, self.dependency)
        self.assertEqual(list(source.iterdir()), [])


class FixtureSchemaTests(WorkspaceTest):
    def setUp(self):
        super().setUp()
        self.directory = self.root / "fixtures"
        self.directory.mkdir()
        for path in (ROOT / "fixtures").glob("*.json"):
            (self.directory / path.name).write_bytes(path.read_bytes())

    def change(self, filename, mutate):
        path = self.directory / filename
        data = json.loads(path.read_text(encoding="utf-8"))
        mutate(data)
        path.write_text(json.dumps(data), encoding="utf-8")

    def test_unknown_event_is_rejected_before_cpp_generation(self):
        self.change("settings.json", lambda c: c["events"].append({"action": "unrecognized"}))
        with self.assertRaisesRegex(ValueError, "invalid event"):
            fixture.load_fixtures(self.directory)

    def test_integer_does_not_silently_replace_toggle_boolean(self):
        self.change("settings.json", lambda c: c["initial"].update(notifications=1))
        with self.assertRaisesRegex(ValueError, "initial.notifications"):
            fixture.load_fixtures(self.directory)

    def test_out_of_model_selection_is_rejected(self):
        self.change("dashboard.json", lambda c: c["list"].update(selection=c["list"]["count"]))
        with self.assertRaisesRegex(ValueError, "selection outside"):
            fixture.load_fixtures(self.directory)

    def test_changed_validation_requires_versioned_domain_contract(self):
        self.change("settings.json", lambda c: c["validation"].update(username_max_codepoints=128))
        with self.assertRaisesRegex(ValueError, "versioned domain contract"):
            fixture.load_fixtures(self.directory)


class ReceiptTests(WorkspaceTest):
    def setUp(self):
        super().setUp()
        (self.root / "dependencies.lock.json").write_text('{"schema_version":1}')
        (self.root / "tools").mkdir()
        self.script = self.root / "tools/subject.py"
        self.output = self.root / "out/result.json"

    def run_subject(self, code, *extra):
        self.script.write_text(code, encoding="utf-8")
        with contextlib.redirect_stdout(io.StringIO()):
            result = runner.main(["--id", "test", "--framework", "graphics-ui", "--workload", "test",
                                  "--output", str(self.output), *extra, "--", sys.executable, str(self.script)], workspace=self.root)
        return result, json.loads(self.output.read_text(encoding="utf-8"))

    def test_record_includes_pre_run_content_and_binary_identity(self):
        result, record = self.run_subject("print('ok')")
        self.assertEqual(result, 0)
        self.assertEqual(record["stdout"], "ok\n")
        self.assertEqual(record["source_sha256"]["tools/subject.py"], runner.sha256(self.script))
        self.assertEqual(len(record["executable"]["sha256"]), 64)
        self.assertFalse(record["source_changed_during_run"])
        self.assertIsNone(record["metrics"]["gpu_ms"])

    def test_failure_is_preserved(self):
        result, record = self.run_subject("import sys; print('rejected',file=sys.stderr); sys.exit(7)")
        self.assertEqual(result, 1)
        self.assertEqual(record["exit_code"], 7)
        self.assertIn("rejected", record["stderr"])

    def test_source_mutation_invalidates_successful_process(self):
        result, record = self.run_subject("from pathlib import Path; Path(__file__).write_text('# modified')")
        self.assertEqual(record["exit_code"], 0)
        self.assertEqual(record["status"], "invalid")
        self.assertTrue(record["source_changed_during_run"])
        self.assertEqual(result, 1)

    def test_timeout_preserves_decoded_unicode_output(self):
        result, record = self.run_subject("import sys,time; sys.stdout.buffer.write('한글'.encode()); sys.stdout.buffer.flush(); time.sleep(10)", "--timeout", "0.5")
        self.assertEqual(result, 1)
        self.assertEqual(record["failure"], "timeout")
        self.assertIn("한글", record["stdout"])
        self.assertNotIn("b'", record["stdout"])

    def test_existing_receipt_is_not_replaced(self):
        self.output.parent.mkdir()
        self.output.write_text("preserve")
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            self.run_subject("raise RuntimeError('must not run')")
        self.assertEqual(self.output.read_text(), "preserve")


class SdkMemoryBudgetTests(unittest.TestCase):
    def memory(self):
        return {"scope": "d3d12-process-adapter-node0", "snapshots": [
            {"stage": stage, "sdk_allocation_bytes": allocation, "sdk_unique_resources": int(allocation > 0),
             "sdk_pending_submissions": 0,
             **{segment: {"query_host_ns": 0, "budget": dict.fromkeys(sdk_renderer.BUDGET_FIELDS, 0), "error": None}
                for segment in ("local", "non_local")}}
            for stage, allocation in (("device-ready", 0), ("layered-submitted", 65536),
                                      ("layered-released", 0), ("study-released", 0))
        ]}

    def test_observed_zero_and_usage_larger_than_budget_are_valid(self):
        memory = self.memory()
        memory["snapshots"][1]["local"]["budget"]["usage_bytes"] = 65536
        sdk_renderer.validate_memory_budget(memory, "18446744073709551615", False)
        with self.assertRaisesRegex(ValueError, "adapter identity"):
            sdk_renderer.validate_memory_budget(memory, "18446744073709551616", False)

    def test_unsupported_is_nullable_and_native_failure_is_visible(self):
        memory = self.memory()
        query = memory["snapshots"][0]["non_local"]
        query.update(budget=None, error={"status": "unsupported", "native_code": -1, "message": "Unavailable"})
        sdk_renderer.validate_memory_budget(memory, "1", False)
        query["error"]["status"] = "error"
        with self.assertRaisesRegex(ValueError, "query failed"):
            sdk_renderer.validate_memory_budget(memory, "1", False)
        query.update(budget=dict.fromkeys(sdk_renderer.BUDGET_FIELDS, 0))
        with self.assertRaisesRegex(ValueError, "observed memory budget"):
            sdk_renderer.validate_memory_budget(memory, "1", False)

    def test_retained_sdk_allocation_cannot_pass_release(self):
        memory = self.memory()
        memory["snapshots"][-1]["sdk_allocation_bytes"] = 1
        with self.assertRaisesRegex(ValueError, "retained after release"):
            sdk_renderer.validate_memory_budget(memory, "1", False)


class SettingsEvidenceTests(WorkspaceTest):
    def valid(self):
        return {"schema_version": 1, "framework": "qt-quick", "complete": True, "stage": 24,
                "checks": [{"id": name, "passed": True} for name in sorted(settings.CHECKS)]}

    def test_failed_focus_cannot_pass_successful_process(self):
        data = self.valid()
        next(c for c in data["checks"] if c["id"] == "S.tab-to-save")["passed"] = False
        with self.assertRaises(ValueError):
            settings.validate_checks(data, "qt-quick")

    def test_incomplete_and_duplicate_evidence_rejected(self):
        data = self.valid()
        settings.validate_checks(data, "qt-quick")
        data["complete"] = False
        with self.assertRaises(ValueError):
            settings.validate_checks(data, "qt-quick")
        data = self.valid()
        data["checks"][-1] = data["checks"][0]
        with self.assertRaises(ValueError):
            settings.validate_checks(data, "qt-quick")

    def test_lossless_capture_conversion_and_corruption(self):
        rgb = bytes([10, 32, 255, 1, 2, 3])
        png = self.root / "capture.png"
        settings.write_png(png, 2, 1, rgb)
        self.assertEqual(settings.read_rgb(png), (2, 1, rgb))
        data = bytearray(png.read_bytes())
        data[45] ^= 1
        png.write_bytes(data)
        with self.assertRaises(ValueError):
            settings.read_rgb(png)

    def test_wrong_theme_and_size_rejected(self):
        prefix = self.root / "capture"
        png = self.root / "capture-dark.png"
        settings.write_png(png, 2, 1, bytes([255, 255, 255, 0, 0, 0]))
        presentation = {"size": [2, 1], "pixel_probes": {"background": [0, 0]}}
        with self.assertRaisesRegex(ValueError, "background"):
            settings.inspect_images(prefix, presentation, {"dark": {"background": "#000000"}})
        presentation["size"] = [1000, 700]
        with self.assertRaisesRegex(ValueError, "size"):
            settings.inspect_images(prefix, presentation, {})


class DashboardEvidenceTests(WorkspaceTest):
    def valid(self):
        return {"schema_version": 1, "framework": "qt-quick", "complete": True, "stage": 11,
                "checks": [{"id": name, "passed": True} for name in sorted(dashboard.CHECKS)],
                "row_samples": [{"model_count": 100000, "submitted_or_realized_rows": 12} for _ in range(4)]}

    def test_unbounded_rows_rejected_despite_passed_assertions(self):
        data = self.valid()
        dashboard.validate_checks(data, "qt-quick", {"list": {"count": 100000}})
        data["row_samples"][1]["submitted_or_realized_rows"] = 100000
        with self.assertRaisesRegex(ValueError, "Unbounded"):
            dashboard.validate_checks(data, "qt-quick", {"list": {"count": 100000}})

    def test_missing_samples_and_duplicate_checks_rejected(self):
        data = self.valid()
        data["row_samples"].pop()
        with self.assertRaises(ValueError):
            dashboard.validate_checks(data, "qt-quick", {"list": {"count": 100000}})
        data = self.valid()
        data["checks"][-1] = data["checks"][0]
        with self.assertRaises(ValueError):
            dashboard.validate_checks(data, "qt-quick", {"list": {"count": 100000}})

    def test_incomplete_retry_cannot_pass(self):
        data = self.valid()
        next(c for c in data["checks"] if c["id"] == "D.retry")["passed"] = False
        with self.assertRaises(ValueError):
            dashboard.validate_checks(data, "qt-quick", {"list": {"count": 100000}})

    def test_wrong_responsive_capture_size_rejected(self):
        prefix = self.root / "dash"
        settings.write_png(self.root / "dash-wide-dark.png", 2, 1, bytes(6))
        with self.assertRaisesRegex(ValueError, "1440x900"):
            dashboard.inspect_images(prefix, {})


class EditorEvidenceTests(WorkspaceTest):
    def valid(self):
        return {"schema_version": 1, "framework": "qt-quick", "complete": True, "stage": 15,
                "checks": [{"id": name, "passed": True} for name in sorted(editor.CHECKS)],
                "final": {"saves": 3, "shown_saves": 3, "drops": 2, "source": "Cube", "target": "Scene", "parent": "Scene",
                          "selection": "Cube", "shown_selection": "Cube", "xyz": [2.5, 1, 0], "model_x": 2.5}}

    def test_initial_parent_is_not_drop_evidence(self):
        data = self.valid()
        editor.validate_checks(data, "qt-quick")
        data["final"]["drops"] = 0
        with self.assertRaisesRegex(ValueError, "initial parent"):
            editor.validate_checks(data, "qt-quick")

    def test_wrong_delivery_identity_rejected(self):
        data = self.valid()
        data["final"]["source"] = "Camera"
        with self.assertRaises(ValueError):
            editor.validate_checks(data, "qt-quick")

    def test_cancel_failure_and_incomplete_run_rejected(self):
        data = self.valid()
        next(c for c in data["checks"] if c["id"] == "E.cancel-drop")["passed"] = False
        with self.assertRaises(ValueError):
            editor.validate_checks(data, "qt-quick")
        data = self.valid()
        data["complete"] = False
        with self.assertRaises(ValueError):
            editor.validate_checks(data, "qt-quick")

    def test_fixture_rejects_changed_drop_contract_and_nonfinite_coordinate(self):
        cases = fixture.load_fixtures(ROOT / "fixtures")
        directory = self.root / "fixtures"
        directory.mkdir()
        for name, case in cases.items():
            (directory / (name + ".json")).write_text(json.dumps(case), encoding="utf-8")
        changed = cases["editor"]
        changed["drag_drop"]["source"] = "Camera"
        path = directory / "editor.json"
        path.write_text(json.dumps(changed), encoding="utf-8")
        with self.assertRaises(ValueError):
            editor_assets.generate(directory, self.root / "generated.hpp")
        changed["drag_drop"]["source"] = "Cube"
        changed["inspector"]["x"] = float("inf")
        path.write_text(json.dumps(changed), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "coordinates"):
            editor_assets.generate(directory, self.root / "generated.hpp")


if __name__ == "__main__":
    unittest.main()
