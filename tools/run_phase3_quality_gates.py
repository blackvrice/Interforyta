"""Collect a P3-04 review from fresh research probes and explicit product dependencies."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

from compare_complexity_diagnostics import capture, read, require, sha, write
from phase3_quality_gates import evaluate
from run_experiment import git, source_manifest
from verify_dsl_incremental import manifest_digest
from verify_lifecycle_study import validate as validate_lifecycle
from verify_platform_input import validate as validate_input
from verify_sdk_renderer import validate as validate_renderer


ROOT = Path(__file__).resolve().parents[1]
CHECKLIST = ROOT / "fixtures/phase3-quality-gates.json"
C2 = ROOT / "benchmarks/results/authoring-prototypes/2026-11-18/controlled-c2-trial-01"


def execute(output, name, command, timeout=90):
    receipt = capture(output, name, command, ROOT, None, timeout=timeout)
    require(receipt["exit_code"] == 0, f"{name} exit {receipt['exit_code']}")
    return receipt


def native_json(output, name, command):
    if not Path(command[0]).is_file():
        raise FileNotFoundError(f"Missing executable: {command[0]}")
    receipt = execute(output, name, command)
    require(not receipt["stderr"], f"{name} emitted unexpected diagnostic output")
    return json.loads(receipt["stdout"])


def ctest_results(build, workspace, output, ctest, expected):
    junit = workspace / "ctest.xml"
    regex = "^(" + "|".join(map(re.escape, expected)) + ")$"
    receipt = capture(output, "ctest-release", [ctest, "--test-dir", build, "-C", "Release", "-R", regex,
                                                "--no-tests=error", "--output-on-failure", "--output-junit", junit],
                      ROOT, None, timeout=240)
    if not junit.is_file():
        return {name: dict(status="BLOCKED", reason="CTest did not publish a result", receipt="ctest-release.json")
                for name in expected}
    (output / junit.name).write_bytes(junit.read_bytes())
    cases = ET.parse(junit).findall(".//testcase")
    by_name = {case.attrib["name"]: case for case in cases}
    require(len(by_name) == len(cases) and set(by_name) <= set(expected), "Unexpected CTest registration or duplicates")
    results = {}
    for name in expected:
        case = by_name.get(name)
        if case is None:
            results[name] = dict(status="BLOCKED", reason="Test is absent from the configured build", receipt="ctest.xml")
            continue
        if case.find("failure") is not None or case.find("error") is not None or case.get("status") == "fail":
            state = "FAIL"
        elif case.find("skipped") is not None or case.get("status") != "run":
            state = "NOT TESTED"
        else:
            state = "PASS"
        results[name] = dict(status=state, receipt="ctest.xml", time_s=float(case.attrib["time"]))
    require(receipt["exit_code"] == 0 or any(row["status"] != "PASS" for row in results.values()),
            "CTest failed outside the registered cases")
    return results


def consumer(build, workspace, output, cmake, ninja):
    stage = workspace / "installed"
    project = workspace / "consumer"
    execute(output, "install", [cmake, "--install", build, "--config", "Release", "--prefix", stage,
                                "--component", "Unspecified"])
    configs = list(stage.rglob("GraphicsUIResearchConfig.cmake"))
    require(len(configs) == 1, "Installed GraphicsUIResearch configuration missing or ambiguous")
    packages = sorted(path.relative_to(stage).as_posix() for path in stage.rglob("*") if path.is_file())
    require(not any("graphicssdk" in name.casefold() or name.startswith("include/graphics/") for name in packages),
            "SDK assets leaked into the GraphicsUI install")
    package_dir = configs[0].parent
    for path in package_dir.glob("*.cmake"):
        require("graphicssdk" not in path.read_text(encoding="utf-8").casefold(), "GraphicsUI export references GraphicsSDK")
    execute(output, "consumer-configure", [cmake, "-S", ROOT / "tests/consumer", "-B", project, "-G", "Ninja Multi-Config",
        f"-DCMAKE_MAKE_PROGRAM={ninja}", f"-DGraphicsUIResearch_DIR={package_dir}",
        "-DCMAKE_DISABLE_FIND_PACKAGE_GraphicsSDK=ON", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"])
    execute(output, "consumer-build", [cmake, "--build", project, "--config", "Release", "--verbose"])
    execute(output, "consumer-run", [project / "Release/consumer.exe"])
    commands = read(project / "compile_commands.json")
    include_path = (stage / "include").as_posix().casefold()
    normalized = [row["command"].replace("\\", "/").casefold() for row in commands]
    require(normalized and all(include_path in row and "sdk-stable" not in row and "graphicssdk" not in row for row in normalized),
            "Consumer compile commands do not isolate installed headers")
    return dict(files=packages, receipt="consumer-run.json", sdk_package_disabled=True)


def verify_pin(output, name, sdk):
    receipt = execute(output, name, [sys.executable, ROOT / "tools/verify_sdk_snapshot.py", sdk])
    result = json.loads(receipt["stdout"])
    require(result["verified"] is True and result["mode"] == "stable", "Expected a verified stable SDK snapshot")
    return dict(**result, receipt=f"{name}.json")


def input_probe(build, output):
    record = native_json(output, "isolated-input", [build / "Release/gui_platform_input_study.exe"])
    validate_input(record)
    return dict(core_cases=len(record["core_cases"]), native_cases=len(record["native_cases"]),
                committed_value=record["committed_value"], receipt="isolated-input.json")


def renderer(build, output, mode):
    name = f"d3d12-{mode}"
    memory = mode in ("hardware", "warp")
    command = [build / "prototypes/renderer-adapter/Release/gui_sdk_renderer_study.exe", mode]
    if memory:
        command.append("--memory-budget")
    record = native_json(output, name, command)
    validate_renderer(record, mode, True, expect_memory_budget=memory)
    require(record["timestamp_queries"] is True, "Registered GPU timestamp evidence is unavailable")
    return dict(
        adapter=record["adapter"], device_fingerprint=record["sdk_fingerprint"],
        frames=len(record["frames"]), rgba_pixels=sum(frame["width"] * frame["height"] for frame in record["frames"]),
        max_rgb_delta=max(frame["max_delta"] for frame in record["frames"]),
        gpu_render_pass_ms=record["gpu_render_pass_ms"], validation_errors=record["validation_errors"],
        recovery_verified=record["recovery_verified"], memory_budget_requested=memory, receipt=f"{name}.json",
    )


def asan_lifecycle(build, output):
    commands = read(build / "compile_commands.json")
    instrumented = [
        command["command"].replace("\\", "/").lower() for command in commands
        if command["file"].replace("\\", "/").endswith("/lifecycle-study/main.cpp")
    ]
    require(any("gui_lifecycle_counts.dir/release" in command and "/fsanitize=address" in command
                for command in instrumented), "Release lifecycle counts binary lacks an AddressSanitizer compile command")
    receipts = []
    for mode in ("retained", "immediate"):
        for size in (32, 512):
            stage = f"asan-{mode}-{size}"
            result = native_json(output, stage, [build / "Release/gui_lifecycle_counts.exe", mode, str(size)])
            validate_lifecycle(result, mode, size, "counts")
            receipts.append(f"{stage}.json")
    return dict(receipts=receipts, instrumented_processes=len(receipts))


def verify_c2(output):
    receipt = execute(output, "c2-archive", [sys.executable, ROOT / "tools/verify_controlled_change.py", C2])
    result = json.loads(receipt["stdout"])
    require(result["status"] == "passed", "Archived C2 validation did not pass")
    return dict(builds=result["builds"], verified_frames=result["verified_frames"], receipt="c2-archive.json")


def run(build, sdk, asan, workspace, output, cmake, ctest, ninja, hardware):
    checklist = read(CHECKLIST)
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    actual_sdk = re.search(r"^GUI_SDK_SOURCE:PATH=(.+)$", cache, re.MULTILINE)
    require(actual_sdk is not None and Path(actual_sdk[1]).resolve() == sdk, "Build has a different SDK snapshot")
    workspace.mkdir(parents=True, exist_ok=False)
    output.mkdir(parents=True, exist_ok=False)
    for spec in checklist["gates"].values():
        for criterion in spec["criteria"]:
            require((ROOT / criterion["design_source"]).is_file(), f"Missing design source: {criterion['id']}")
    before = source_manifest(ROOT)
    checks = {}

    def collect(name, probe):
        try:
            checks[name] = dict(**probe(), status="PASS")
        except FileNotFoundError as error:
            checks[name] = dict(status="BLOCKED", reason=str(error))
        except (OSError, ValueError, KeyError, TypeError, subprocess.TimeoutExpired) as error:
            checks[name] = dict(status="FAIL", reason=str(error))

    collect("sdk-pin-before", lambda: verify_pin(output, "sdk-pin-before", sdk))
    checks.update(ctest_results(build, workspace, output, ctest, checklist["ctest"]))
    collect("installed-consumer", lambda: consumer(build, workspace, output, cmake, ninja))
    collect("isolated-input", lambda: input_probe(build, output))
    if asan is None:
        checks["asan-lifecycle"] = dict(status="NOT TESTED", reason="No ASan build supplied")
    else:
        collect("asan-lifecycle", lambda: asan_lifecycle(asan, output))
    for mode in ("warp", "recover-warp", "hardware", "validation"):
        if mode in ("hardware", "validation") and not hardware:
            checks[f"d3d12-{mode}"] = dict(status="NOT TESTED", reason="Hardware runs were not requested")
        else:
            collect(f"d3d12-{mode}", lambda: renderer(build, output, mode))
    collect("sdk-pin-after", lambda: verify_pin(output, "sdk-pin-after", sdk))
    if checks["sdk-pin-before"]["status"] == checks["sdk-pin-after"]["status"] == "PASS":
        require(all(checks["sdk-pin-before"][key] == checks["sdk-pin-after"][key] for key in ("commit", "manifest_sha256", "file_count")),
                "Verified SDK pin differed between runs")
    fingerprints = {row["device_fingerprint"] for name, row in checks.items()
                    if name.startswith("d3d12-") and row["status"] == "PASS"}
    require(len(fingerprints) <= 1, "D3D12 processes used different SDK build fingerprints")
    collect("c2-archive", lambda: verify_c2(output))
    require(source_manifest(ROOT) == before, "GraphicsUI sources changed during the review")

    assessment = evaluate(checklist, checks)
    write(output / "summary.json", dict(
        case_id=checklist["case_id"], review_completed=True, **assessment,
        checklist_sha256=sha(CHECKLIST.read_bytes()), parent_source_commit=git(ROOT, "rev-parse", "HEAD"),
        source_manifest_sha256=manifest_digest(before), configuration="Release", checks=checks,
        artifacts_sha256={path.name: sha(path.read_bytes()) for path in sorted(output.iterdir()) if path.is_file()},
    ))
    print(f"Reviewed {sum(len(gate['criteria']) for gate in assessment['gates'].values())} criteria, "
          f"{sum(check['status'] == 'PASS' for check in checks.values())}/{len(checks)} probes passed, "
          f"quality prerequisite: {assessment['quality_prerequisite']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("build", "sdk", "workspace", "output", "ninja"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    parser.add_argument("--asan-build", type=Path)
    parser.add_argument("--cmake", default="cmake")
    parser.add_argument("--ctest", default="ctest")
    parser.add_argument("--hardware", action="store_true")
    args = parser.parse_args()
    try:
        require(os.name == "nt", "Use a Windows MSVC x64 developer shell")
        workspace, output, build = args.workspace.resolve(), args.output.resolve(), args.build.resolve(strict=True)
        require(workspace.is_relative_to(ROOT / "out") and build.is_relative_to(ROOT / "out")
                and not workspace.is_relative_to(build) and not build.is_relative_to(workspace)
                and not output.is_relative_to(workspace) and not workspace.is_relative_to(output),
                "Use a separate, new out workspace and report directory")
        ninja = args.ninja.resolve(strict=True)
        os.environ["PATH"] = str(ninja.parent) + os.pathsep + os.environ["PATH"]
        run(build, args.sdk.resolve(strict=True), args.asan_build.resolve(strict=True) if args.asan_build else None,
            workspace, output, args.cmake, args.ctest, ninja, args.hardware)
    except (OSError, ValueError, KeyError, TypeError, subprocess.TimeoutExpired, ET.ParseError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
