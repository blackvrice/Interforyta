"""Execute a registered known binding mutation, prove UI rejection and restore exact source bytes."""
import argparse
import difflib
import json
import os
from pathlib import Path
import sys

import change_trial as journal
import run_experiment as runner
import verify_m1
from verify_settings import read_rgb, write_png

ROOT = Path(__file__).resolve().parents[1]
FAILURE_CHECKS = ["M.variant", "M.loading", "M.font", "M.cards", "M.components", "M.spacing",
                  "M.initial-binding", "M.wide-layout", "M.model-update", "M.render-update"]


def registered_case(protocol, framework):
    if (protocol.get("schema_version") != 1 or protocol.get("case_id") != "d1-stale-latency-v1"
            or protocol.get("ranking_allowed") is not False or protocol.get("expected_failure") != "M.render-update"
            or protocol.get("expected_model") != 42 or protocol.get("expected_card") != "Latency: 24 ms"):
        raise ValueError("Unsupported diagnostic protocol")
    cases = protocol["cases"]
    if ([case["framework"] for case in cases] != protocol["framework_order"] or len(cases) != 4
            or {case["framework"] for case in cases} != set(journal.SCOPES)):
        raise ValueError("Expected four registered framework cases in order")
    case = next(c for c in cases if c["framework"] == framework)
    if (framework not in journal.SCOPES or not case["path"].startswith(journal.SCOPES[framework])
            or not (ROOT / case["path"]).resolve().is_relative_to((ROOT / journal.SCOPES[framework]).resolve())
            or case["short"] != verify_m1.FRAMEWORKS[framework]
            or case["target"] != "gui_competitor_" + case["short"]):
        raise ValueError("Mutation path/target outside the declared framework")
    return case


def mutate(original, before, after):
    before, after = before.encode("utf-8"), after.encode("utf-8")
    if not before or before == after or original.count(before) != 1:
        raise ValueError("Mutation must match exactly one source site")
    return original.replace(before, after, 1)


def restore(path, original, mutated):
    current = path.read_bytes()
    if current == original:
        return "already-original"
    if current != mutated:
        raise ValueError("Concurrent source edit detected; preserving it without overwrite")
    path.write_bytes(original)
    return "restored"


def validate_rejection(record, checks, framework):
    if (record.get("status") != "failed" or record.get("exit_code") != 1 or record.get("failure") is not None
            or record.get("framework") != framework or record.get("source_changed_during_run") is not False
            or record.get("executable_changed_during_run") is not False or "M.render-update" not in record.get("stderr", "")):
        raise ValueError("Process did not fail solely through the expected UI assertion")
    items = checks.get("checks", [])
    if (checks.get("schema_version") != 1 or checks.get("framework") != framework
            or checks.get("complete") is not False or checks.get("stage") != 2
            or [item.get("id") for item in items] != FAILURE_CHECKS
            or any(item.get("passed") is not True for item in items[:-1])
            or items[-1].get("passed") is not False or checks.get("failure_capture_ok") is not True
            or checks.get("final", {}).get("latency_ms") != 42
            or checks.get("observed_cards") != ["Projects: 12", "Active jobs: 3", "Completed: 48", "Latency: 24 ms"]):
        raise ValueError("Expected model 42 / observed card 24 and sole M.render-update failure")


def archive_capture(prefix, suffix):
    png = Path(str(prefix) + suffix + ".png")
    source = png if png.exists() else png.with_suffix(".ppm")
    width, height, pixels = read_rgb(source)
    if (width, height) != (1440, 900):
        raise ValueError("Diagnostic screenshot dimensions differ")
    tokens = json.loads((ROOT / "fixtures/tokens.json").read_text(encoding="utf-8"))
    for x, y, color in [(1430, 890, tokens["dark"]["background"][1:]), (1400, 120, tokens["dark"]["surface"][1:]), (273, 255, "a778ed")]:
        if pixels[(y * width + x) * 3:(y * width + x) * 3 + 3].hex() != color:
            raise ValueError("Diagnostic screenshot palette differs")
    if source.suffix == ".ppm":
        write_png(png, width, height, pixels)
    return {"path": str(png), "sha256": runner.sha256(png)}


def execute(root, output, case, label, command):
    receipt = output / (label + ".json")
    journal.append(output, "process-start", {"label": label, "command": command})
    code = runner.main(["--id", output.name + "-" + label, "--framework", case["framework"],
        "--workload", "d1-stale-latency-" + label, "--configuration", "Release", "--compiler", "MSVC-19.44",
        "--timeout", "180", "--output", str(receipt), "--", *command], workspace=root)
    record = json.loads(receipt.read_text(encoding="utf-8"))
    journal.append(output, "process-end", {"label": label, "receipt": receipt.name,
        "receipt_sha256": runner.sha256(receipt), "status": record["status"], "exit_code": record["exit_code"],
        "process_wall_ms": record["process_wall_ms"]})
    return code, record


def run(args):
    output = args.output.resolve()
    if not output.is_relative_to(ROOT / "benchmarks/results/debug-binding"):
        raise ValueError("Output must be below benchmarks/results/debug-binding")
    protocol_path = ROOT / "fixtures/debug-binding.json"
    case = registered_case(json.loads(protocol_path.read_text(encoding="utf-8")), args.framework)
    dirty = runner.git(ROOT, "status", "--porcelain", "--", *runner.SOURCE_DIRS, *runner.SOURCE_FILES)
    if dirty is None or dirty:
        raise ValueError("Commit preparation/source before starting a registered mutation")
    source = ROOT / case["path"]
    original = source.read_bytes()
    mutated = mutate(original, case["before"], case["after"])
    binary = (args.build / "benchmarks/competitors" / args.framework / "Release" / (case["target"] + ".exe")).resolve()
    if not binary.is_file():
        raise ValueError("Build baseline target before starting the cycle")
    output.mkdir(parents=True, exist_ok=False)
    before = runner.source_manifest(ROOT)
    start = journal.append(output, "begin", {"framework": args.framework, "case_id": "d1-stale-latency-v1",
        "head": runner.git(ROOT, "rev-parse", "HEAD"), "protocol_sha256": runner.sha256(protocol_path),
        "source_before": before, "binary_before": runner.executable_info(str(binary), ROOT),
        "ttd_s": None, "active_edit_s": None, "blind_diagnosis": False, "ranking_allowed": False})
    if args.qt_prefix:
        qt = args.qt_prefix.resolve()
        os.environ["PATH"] = str(qt / "bin") + os.pathsep + os.environ.get("PATH", "")
        os.environ["QT_PLUGIN_PATH"] = str(qt / "plugins")
        os.environ["QML2_IMPORT_PATH"] = str(qt / "qml")
    build = ["cmake", "--build", str(args.build.resolve()), "--config", "Release", "--target", case["target"], "--parallel", "2"]

    def passing(label, command):
        code, record = execute(ROOT, output, case, label, command)
        if code or record["status"] != "passed":
            raise ValueError("Required process failed: " + label)
        return record

    def acceptance(label):
        command = [sys.executable, str(ROOT / "tools/verify_m1.py"), "--framework", args.framework,
            "--binary", str(binary), "--output", str(output / label)]
        passing(label, command)
        data = verify_m1.validate_evidence(output / label / "evidence.json")
        receipt = json.loads(Path(data["ui_receipt"]).read_text(encoding="utf-8"))
        if receipt["source_sha256"] != runner.source_manifest(ROOT) or receipt["executable"] != runner.executable_info(str(binary), ROOT):
            raise ValueError("UI acceptance does not match current source/binary")
        return data

    result = {"schema_version": 1, "framework": args.framework, "status": "failed", "ttd_s": None,
              "human_debug_s": None, "active_edit_s": None, "ranking_allowed": False}
    try:
        passing("baseline-build", build)
        acceptance("baseline-ui")
        if runner.source_manifest(ROOT) != before:
            raise ValueError("Baseline source changed")
        patch = "".join(difflib.unified_diff(original.decode("utf-8").splitlines(True), mutated.decode("utf-8").splitlines(True),
            fromfile="a/" + case["path"], tofile="b/" + case["path"]))
        (output / "mutation.patch").write_bytes(patch.encode("utf-8"))
        source.write_bytes(mutated)
        journal.append(output, "injected", {"path": case["path"], "source_sha256": runner.sha256(source),
            "patch_sha256": runner.sha256(output / "mutation.patch"), "mechanism": case["mechanism"]})
        passing("mutated-build", build)
        broken = output / "broken-ui"
        broken.mkdir()
        prefix = broken / case["short"]
        code, record = execute(ROOT, output, case, "broken-ui-process", [str(binary), "--verify-m1", str(prefix)])
        checks_path = Path(str(prefix) + "-checks.json")
        checks = json.loads(checks_path.read_text(encoding="utf-8"))
        validate_rejection(record, checks, args.framework)
        images = [archive_capture(prefix, suffix) for suffix in ("-wide-dark", "-failure")]
        journal.append(output, "detected", {"checks_sha256": runner.sha256(checks_path), "model": 42,
            "observed_card": checks["observed_cards"][3], "assertion": "M.render-update", "images": images})
        restored = restore(source, original, mutated)
        journal.append(output, "restored", {"result": restored, "source_sha256": runner.sha256(source)})
        passing("repaired-build", build)
        repaired = acceptance("repaired-ui")
        if runner.source_manifest(ROOT) != before or runner.sha256(protocol_path) != start["protocol_sha256"]:
            raise ValueError("Final source/protocol differs from registered baseline")
        for event in journal.events(output):
            if event["kind"] == "process-end" and runner.sha256(output / event["receipt"]) != event["receipt_sha256"]:
                raise ValueError("Process receipt modified")
        now = journal.stamp()
        result.update(status="passed", cycle_wall_s=journal.elapsed_seconds(start["clock"], now),
            expected_rejection=True, restored_exact_bytes=True, repaired_checks=19,
            failure_checks=str(checks_path), failure_checks_sha256=runner.sha256(checks_path),
            repaired_evidence=str(output / "repaired-ui/evidence.json"),
            repaired_evidence_sha256=runner.sha256(output / "repaired-ui/evidence.json"))
        journal.append(output, "finish", {"clock": now, **result})
    except Exception as error:
        result["failure"] = str(error)
        try:
            result["cleanup"] = restore(source, original, mutated)
            journal.append(output, "cleanup", {"result": result["cleanup"], "source_sha256": runner.sha256(source)})
        except (OSError, ValueError) as cleanup_error:
            result["cleanup_failure"] = str(cleanup_error)
        journal.append(output, "failed", result)
    journal.put(output / "summary.json", result)
    print(json.dumps({"status": result["status"], "summary": str(output / "summary.json")}), flush=True)
    return 0 if result["status"] == "passed" else 1


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--framework", choices=list(journal.SCOPES), required=True)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--qt-prefix", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    return run(parser.parse_args(argv))


if __name__ == "__main__":
    raise SystemExit(main())
