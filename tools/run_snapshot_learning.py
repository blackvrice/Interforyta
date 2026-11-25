"""Measure a reproducible UI edit using the installed counter exercise."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import time


def digest(value):
    return hashlib.sha256(value).hexdigest()


def normalized(value):
    return value.replace(b"\r\n", b"\n")


def run(args, log, *, expect_failure=False):
    start = time.perf_counter()
    result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180, check=False)
    elapsed = (time.perf_counter() - start) * 1000
    log.write_bytes(result.stdout)
    if (result.returncode != 0) != expect_failure:
        raise RuntimeError(f"Unexpected exit {result.returncode}. See {log}")
    return elapsed, result.stdout


def measure_round(example, prefix, folder, generator):
    source = folder / "source"
    build = folder / "build"
    shutil.copytree(example, source)
    source_file = source / "counter.cpp"
    baseline = source / "counter.txt"
    original_source = source_file.read_bytes()
    original_baseline = baseline.read_bytes()
    old_caption = b'counter_caption = "Count: ";'
    if original_source.count(old_caption) != 1 or original_baseline.count(b'text "Count: ') != 3:
        raise ValueError("The packaged counter differs from the registered exercise")
    new_source = original_source.replace(old_caption, b'counter_caption = "Total: ";')
    expected = normalized(original_baseline).replace(b'text "Count: ', b'text "Total: ')

    configure = ["cmake", "-S", str(source), "-B", str(build), "-DCMAKE_BUILD_TYPE=Release",
                 f"-DCMAKE_PREFIX_PATH={prefix}", "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF",
                 "-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF"]
    if generator:
        configure += ["-G", generator]
    run(configure, folder / "configure.log")
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    package = re.search(r"^GraphicsUI_DIR:PATH=(.+)$", cache, re.MULTILINE)
    if not package or not Path(package.group(1)).resolve().is_relative_to(prefix):
        raise RuntimeError("CMake did not use the requested installed GraphicsUI")

    build_args = ["cmake", "--build", str(build), "--config", "Release", "--parallel", "2"]
    test_args = ["ctest", "--test-dir", str(build), "-C", "Release", "-R", "^core_learning_counter_snapshot_contracts$",
                 "--no-tests=error", "--output-on-failure"]
    run(build_args, folder / "baseline-build.log")
    run(test_args, folder / "baseline-test.log")
    capture = build / "counter-Release.actual.txt"
    repeated = build / "counter-Release.actual.txt.repeat"

    try:
        started = time.perf_counter()
        source_file.write_bytes(new_source)
        build_ms, _ = run(build_args, folder / "change-build.log")
        detect_ms, transcript = run(test_args, folder / "stale-reference.log", expect_failure=True)
        raw_capture = capture.read_bytes()
        actual = normalized(raw_capture)
        diagnostic = transcript.decode("utf-8", errors="replace")
        if not all(re.search(pattern, diagnostic) for pattern in (
                r"First differing line 4\b", r'expected\s+\| text "Count: 0"', r'actual\s+\| text "Total: 0"')):
            raise RuntimeError(f"The failure did not identify the edited caption. See {folder / 'stale-reference.log'}")
        if actual != expected or repeated.read_bytes() != raw_capture or baseline.read_bytes() != original_baseline:
            raise RuntimeError("The observed edit changed more than the three captions or overwrote the baseline")
        (folder / "changed-snapshot.txt").write_bytes(actual)
        baseline.write_bytes(actual)
        accepted_ms, _ = run(test_args, folder / "updated-reference.log")
        change_ms = (time.perf_counter() - started) * 1000
    finally:
        source_file.write_bytes(original_source)
        baseline.write_bytes(original_baseline)

    run(build_args, folder / "restore-build.log")
    run(test_args, folder / "restore-test.log")
    restored_capture = capture.read_bytes()
    restored = normalized(restored_capture)
    if restored != normalized(original_baseline) or repeated.read_bytes() != restored_capture:
        raise RuntimeError("The original snapshot was not recovered")
    return {"round": folder.name, "change_to_verified_snapshot_ms": change_ms, "incremental_build_ms": build_ms,
            "stale_reference_check_ms": detect_ms, "updated_reference_check_ms": accepted_ms,
            "change": {"first_line": 4, "caption_lines": 3, "baseline_sha256": digest(normalized(original_baseline)),
                       "edited_sha256": digest(actual), "restored_sha256": digest(restored)},
            "stale_reference_log_sha256": digest(transcript)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--example", type=Path, required=True, help="Installed share/GraphicsUI/examples/snapshot directory")
    parser.add_argument("--prefix", type=Path, required=True, help="GraphicsUI Core install prefix")
    parser.add_argument("--work", type=Path, required=True, help="New directory for independent copies and logs")
    parser.add_argument("--generator", help="Optional CMake generator")
    parser.add_argument("--rounds", type=int, default=4)
    args = parser.parse_args()
    example = args.example.resolve(strict=True)
    prefix = args.prefix.resolve(strict=True)
    work = args.work.resolve()
    if args.rounds < 1 or work.is_relative_to(example) or work.is_relative_to(prefix):
        parser.error("Use a positive round count and an output directory outside the example and install prefix")
    work.mkdir(parents=True)
    rounds = [measure_round(example, prefix, work / f"round-{index + 1:02d}", args.generator) for index in range(args.rounds)]
    metrics = ("change_to_verified_snapshot_ms", "incremental_build_ms", "stale_reference_check_ms", "updated_reference_check_ms")
    report = {"schema_version": 1, "exercise": "counter_caption_count_to_total", "configuration": "Release",
              "cmake_generator": args.generator, "rounds": rounds,
              "median_ms": {key: statistics.median(entry[key] for entry in rounds) for key in metrics}}
    (work / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(report["median_ms"]))


if __name__ == "__main__":
    main()
