"""Run preregistered P1-08 changes and source-masked repairs in a pinned R4 snapshot."""

import argparse
from collections import Counter
import difflib
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys
import time

from compare_complexity_diagnostics import capture, read, require, sha, snapshot, write
from diagnose_component_labels import MANUAL
import run_experiment as runner
import runtime_components as contract
import verify_runtime_components as rgb


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "fixtures/repeated-change-trial.json"
SOLVER = ROOT / "tools/diagnose_component_labels.py"
TARGETS = tuple(rgb.HOSTS)
OBSERVATION = re.compile(r'M2_label actual ("[^"\\]*") expected ("[^"\\]*") model ("[^"\\]*")')
OVERLAY = "benchmarks/competitors/common/runtime_components_host.hpp"


def validate_schedule(registration):
    require(registration["schema_version"] == 1 and registration["count"] == 100
            and registration["state_update_text_half_width"] == 120, "Unexpected trial scope")
    rounds = registration["rounds"]
    require(len(rounds) == len(TARGETS) and set(registration["changes"]) == set(TARGETS), "Incomplete schedule")
    pairs = Counter()
    treatments = Counter()
    for round_ in rounds:
        order = round_["order"]
        require(len(order) == len(TARGETS) and set(order) == set(TARGETS), "Repeated or missing target")
        pairs.update(zip(order, order[1:]))
        treatments[(round_["fault_prefix"], round_["candidate_order"])] += 1
        require(round_["fault_prefix"] != registration["prefix"], "Fault matches intended prefix")
    require(pairs == Counter({(a, b): 1 for a in TARGETS for b in TARGETS if a != b}), "Adjacency is unbalanced")
    require(all(set(position) == set(TARGETS) for position in zip(*(row["order"] for row in rounds))),
            "Positions are unbalanced")
    require(len(treatments) == 4 and set(treatments.values()) == {1}
            and {order for _, order in treatments} == {"ascending", "descending"}
            and len({fault for fault, _ in treatments}) == 2, "Fault and candidate orders are unbalanced")


def replace_once(content, old, new):
    require(content.count(old) == 1, "Registered edit must match exactly once: " + old)
    return content.replace(old, new, 1)


def apply_overlay(source, output):
    path = source / OVERLAY
    before = path.read_bytes().decode("utf-8")
    after = replace_once(before, "#include <cstdint>\n", "#include <cstdint>\n#include <cstdlib>\n")
    anchor = "            const auto expected = domain.probe(probe_ids_[i]);\n"
    after = replace_once(after, anchor, anchor + '''            const auto* requested = std::getenv("GUI_M2_EXPECT_PREFIX");
            const auto expected_label = std::string(requested ? requested : "") + expected.label;
            if (unit.label != expected_label) {
                std::ostringstream diagnostic;
                diagnostic << "M2_label actual " << std::quoted(unit.label)
                           << " expected " << std::quoted(expected_label)
                           << " model " << std::quoted(expected.label);
                throw std::runtime_error(diagnostic.str());
            }
''')
    after = replace_once(after, "unit.label != expected.label || !close", "!close")
    record_diff(output / "oracle.diff", OVERLAY, before, after)
    path.write_bytes(after.encode("utf-8"))


def record_diff(path, name, before, after):
    before_lines, after_lines = before.splitlines(keepends=True), after.splitlines(keepends=True)
    diff = "".join(difflib.unified_diff(before_lines, after_lines, "a/" + name, "b/" + name))
    path.write_bytes(diff.encode("utf-8"))
    require(diff, "Missing edit diff")
    lines = diff.splitlines()[2:]
    return dict(files=1, added=sum(line.startswith("+") for line in lines),
                removed=sum(line.startswith("-") for line in lines), sha256=runner.sha256(path))


def observed_mismatch(receipt):
    require(receipt["exit_code"] == 1, "Fault must fail in native rendering with exit 1")
    matches = OBSERVATION.findall(receipt["stderr"])
    require(len(matches) == 1, "Expected one native label mismatch")
    values = (json.loads(value) for value in matches[0])
    return dict(zip(("actual", "expected", "model"), values))


def native_witness(run, framework, prefix, count, protocol, pilot):
    require(run["exit_code"] == 0, "Offscreen preview failed: " + run["stage"])
    trace = json.loads(run["stdout"])
    require(trace.get("execution_mode") == "offscreen-pilot"
            and trace.get("window_presented") is False
            and trace.get("variant") == rgb.HOSTS[framework][1]
            and trace.get("render_backend") == rgb.BACKENDS[framework], "Offscreen identity mismatch")
    for sample in trace["samples"]:
        for probe in sample["observation"]["probes"]:
            require(probe["label"].startswith(prefix), "Missing observed display prefix")
            probe["label"] = probe["label"][len(prefix):]
    samples = contract.validate_trace(trace, framework, count, pilot=True, protocol=protocol)
    for sample in samples:
        rgb.validate_rgb_sample(sample, protocol, pilot)
    times = [row["request_to_rgb_ms"] for row in samples if row["operation"] == "state_update" and not row["warmup"]]
    return dict(samples=len(samples), state_update_rgb_median_ms=statistics.median(times))


def blind_plan(output, blind_cwd, folder, mismatch, order):
    files = {path.name: path.read_bytes().decode("utf-8") for path in sorted(folder.iterdir())
             if path.is_file() and path.suffix in MANUAL}
    request = dict(**mismatch, files=files, order=order)
    payload = json.dumps(request, sort_keys=True, ensure_ascii=True).encode("ascii")
    command = [sys.executable, "-I", str(SOLVER)]
    start = time.monotonic_ns()
    run = subprocess.run(command, input=payload, cwd=blind_cwd, capture_output=True, timeout=30)
    elapsed = (time.monotonic_ns() - start) / 1e6
    write(output / "blind-plan.json", dict(command=command, cwd=str(blind_cwd), payload_sha256=sha(payload),
          input_keys=sorted(request), observation=mismatch, candidate_order=order,
          files={name: sha(content.encode("utf-8")) for name, content in files.items()},
          stdout=run.stdout.decode("utf-8"), stderr=run.stderr.decode("utf-8"),
          exit_code=run.returncode, wall_ms=elapsed))
    require(run.returncode == 0, "Source-masked planner failed")
    return files, json.loads(run.stdout)["candidates"]


class Trial:
    def __init__(self, work, output, deps, registration):
        self.work, self.output = work, output
        self.source = snapshot(work, registration["baseline_commit"])
        self.build_dir = work / "build"
        self.blind_dir = work / "blind"
        self.blind_dir.mkdir()
        self.frames = work / "frames"
        self.frames.mkdir()
        self.qt = deps / "Qt/6.8.3/msvc2022_64"
        self.env = {**os.environ, "VSLANG": "1033", "QT_PLUGIN_PATH": str(self.qt / "plugins"),
                    "QML2_IMPORT_PATH": str(self.qt / "qml"),
                    "PATH": str(self.qt / "bin") + os.pathsep + os.environ["PATH"]}
        self.count = registration["count"]
        self.text_half_width = registration["state_update_text_half_width"]
        self.protocol, self.pilot = contract.load_protocol(), rgb.load_rgb_protocol()
        self.baseline_manifest = runner.source_manifest(self.source)
        self.pristine_overlay = (self.source / OVERLAY).read_bytes()
        apply_overlay(self.source, output)
        self.overlay_manifest = runner.source_manifest(self.source)
        require({path for path in self.baseline_manifest if self.baseline_manifest[path] != self.overlay_manifest[path]}
                == {OVERLAY}, "Unexpected oracle overlay")
        setup = capture(output, "configure", ["cmake", "-S", self.source, "-B", self.build_dir,
                        "-G", "Visual Studio 17 2022", "-A", "x64", "-DBUILD_TESTING=OFF",
                        "-DGUI_BUILD_QT=ON", "-DGUI_BUILD_SLINT=ON", "-DGUI_BUILD_IMGUI=ON", "-DGUI_BUILD_RMLUI=ON",
                        "-DCMAKE_CXX_FLAGS=/D_CRT_SECURE_NO_WARNINGS",
                        f"-DQt6_DIR={self.qt / 'lib/cmake/Qt6'}", f"-DSlint_DIR={deps / 'slint-portable/lib/cmake/Slint'}",
                        f"-DIMGUI_SOURCE={deps / 'dear-imgui'}", f"-DRMLUI_SOURCE={deps / 'rmlui'}",
                        f"-DFREETYPE_SOURCE={deps / 'freetype'}"], self.source, self.env, timeout=360)
        require(setup["exit_code"] == 0, "Isolated CMake configure failed")
        for framework in TARGETS:
            warmup = self.build(output, f"prepare-{rgb.HOSTS[framework][0]}", framework)
            require(warmup["exit_code"] == 0, f"Cold build failed: {framework}")

    def build(self, output, stage, framework):
        return capture(output, f"{stage}-build", ["cmake", "--build", self.build_dir, "--config", "Release",
                       "--target", f"gui_components_{rgb.HOSTS[framework][0]}", "--parallel", "4"],
                       self.source, self.env, timeout=900)

    def preview(self, output, stage, framework, prefix):
        directory = self.frames / f"{output.name}-{stage}"
        binary = rgb.host_binary(self.build_dir, "Release", framework)
        run = capture(output, f"{stage}-preview", [binary, self.count, "--offscreen-pilot", directory],
                      self.source, {**self.env, "GUI_M2_EXPECT_PREFIX": prefix}, timeout=self.pilot["process_timeout_s"])
        return run, directory

    def verified_preview(self, output, stage, framework, prefix, run, directory, publish_image):
        summary = native_witness(run, framework, prefix, self.count, self.protocol, self.pilot)
        images, changed = rgb.check_frames(directory, self.protocol, text_half_width=self.text_half_width)
        for operation, image in images.items():
            image.pop("path")
            if publish_image and operation == "state_update":
                name = f"{stage}-state_update.png"
                shutil.copyfile(directory / "state_update.png", output / name)
                image["published_path"] = name
        return dict(**summary, preview_ms=run["wall_ms"], frames=images, changed_state_pixels=changed)

    def stage(self, output, name, framework, prefix, *, publish_image=False):
        build = self.build(output, name, framework)
        require(build["exit_code"] == 0, f"Incremental build failed: {output.name}/{name}")
        run, directory = self.preview(output, name, framework, prefix)
        verified = self.verified_preview(output, name, framework, prefix, run, directory, publish_image)
        return dict(build_ms=build["wall_ms"], **verified)

    def repair(self, output, framework, prefix, folder, path, good, mismatch, order, publish_image):
        start = time.monotonic_ns()
        sources, plan = blind_plan(output, self.blind_dir, folder, mismatch, order)
        attempts = []
        for index, candidate in enumerate(plan, 1):
            stage = f"candidate-{index:02d}"
            name, offset, old, new = (candidate[key] for key in ("file", "offset", "before", "after"))
            original = sources[name]
            subject = folder / name
            require(subject.read_bytes() == original.encode("utf-8") and offset >= 0
                    and original[offset:offset + len(old)] == old, "Candidate context differs")
            amended = original[:offset] + new + original[offset + len(old):]
            record_diff(output / f"{stage}.diff", subject.relative_to(self.source).as_posix(), original, amended)
            subject.write_bytes(amended.encode("utf-8"))
            build = self.build(output, stage, framework)
            attempt = dict(candidate=candidate, build_ms=build["wall_ms"], build_exit=build["exit_code"])
            attempts.append(attempt)
            if build["exit_code"] == 0:
                run, directory = self.preview(output, stage, framework, prefix)
                attempt.update(preview_exit=run["exit_code"], preview_ms=run["wall_ms"])
                if run["exit_code"] == 0:
                    attempt["verified"] = self.verified_preview(output, stage, framework, prefix, run, directory, publish_image)
                    require(subject == path and subject.read_bytes() == good,
                            "Passing candidate did not reproduce registered change")
                    return attempts, (time.monotonic_ns() - start) / 1e6
                attempt["observed"] = observed_mismatch(run)
                require(attempt["observed"] == mismatch, "Unexpected failure after candidate")
            subject.write_bytes(original.encode("utf-8"))
        raise ValueError("No verified repair: " + output.name)

    def case(self, round_no, position, framework, registration, round_):
        short = rgb.HOSTS[framework][0]
        output = self.output / f"r{round_no:02d}-{short}"
        output.mkdir()
        folder = self.source / "benchmarks/competitors" / framework
        patch = registration["changes"][framework]
        path = folder / patch["file"]
        name = path.relative_to(self.source).as_posix()
        original = path.read_bytes()
        require(sha(original) == self.overlay_manifest[name], "Case must start at original bytes")
        baseline = self.stage(output, "baseline", framework, "")
        start = time.monotonic_ns()
        after = before = original.decode("utf-8")
        for old, new in patch["replacements"]:
            after = replace_once(after, old, new)
        good = after.encode("utf-8")
        change = record_diff(output / "change.diff", name, before, after)
        path.write_bytes(good)
        prefix = registration["prefix"]
        changed = self.stage(output, "changed", framework, prefix, publish_image=round_no == 1)
        change_ms = (time.monotonic_ns() - start) / 1e6
        wrong = round_["fault_prefix"]
        faulty = replace_once(after, json.dumps(prefix), json.dumps(wrong))
        fault = record_diff(output / "fault.diff", name, after, faulty)
        path.write_bytes(faulty.encode("utf-8"))
        fault_build = self.build(output, "fault", framework)
        require(fault_build["exit_code"] == 0, "Registered fault did not build")
        run, _ = self.preview(output, "fault", framework, prefix)
        mismatch = observed_mismatch(run)
        require(mismatch == dict(actual=wrong + "Item 0", expected=prefix + "Item 0", model="Item 0"),
                "Observed failure differs from the registered symptom")
        attempts, diagnosis_ms = self.repair(output, framework, prefix, folder, path, good, mismatch,
                                             round_["candidate_order"], round_no == 1)
        path.write_bytes(original)
        restored = self.stage(output, "restored", framework, "")
        require(runner.source_manifest(self.source) == self.overlay_manifest, "Case leaked source edits")
        result = dict(round=round_no, position=position, framework=framework, baseline=baseline, change=change,
                      changed=changed, fault=dict(diff=fault, observed=mismatch, build_ms=fault_build["wall_ms"],
                                                 preview_ms=run["wall_ms"]),
                      attempts=attempts, restored=restored, automated_change_ms=change_ms,
                      automated_diagnosis_ms=diagnosis_ms, author_ttm_ms=None, human_ttd_ms=None,
                      original_sha256=sha(original), changed_sha256=sha(good), faulty_sha256=sha(faulty.encode("utf-8")))
        write(output / "case.json", result)
        print(f"P1-08 round {round_no} {framework}: verified after {len(attempts)} candidate(s)", flush=True)
        return dict(path=output.name, **{key: result[key] for key in
                    ("round", "position", "framework", "automated_change_ms", "automated_diagnosis_ms")},
                    change_build_ms=changed["build_ms"], change_preview_ms=changed["preview_ms"],
                    change_rgb_ms=changed["state_update_rgb_median_ms"], attempts=len(attempts))


def run(work, output, deps, *, pilot_only=False):
    registration = read(FIXTURE)
    validate_schedule(registration)
    work.mkdir(parents=True)
    output.mkdir(parents=True)
    repo_before = runner.source_manifest(ROOT)
    trial = Trial(work, output, deps, registration)
    write(output / "inputs.json", dict(registration=registration, fixture_sha256=runner.sha256(FIXTURE),
          baseline_source_manifest=trial.baseline_manifest, overlay_source_sha256=trial.overlay_manifest[OVERLAY],
          controller_sha256=runner.sha256(Path(__file__)), planner_sha256=runner.sha256(SOLVER)))
    results = []
    rounds = registration["rounds"][:1] if pilot_only else registration["rounds"]
    for round_no, round_ in enumerate(rounds, 1):
        for position, framework in enumerate(round_["order"], 1):
            results.append(trial.case(round_no, position, framework, registration, round_))
    (trial.source / OVERLAY).write_bytes(trial.pristine_overlay)
    require(runner.source_manifest(trial.source) == trial.baseline_manifest, "Snapshot was not restored")
    require(runner.source_manifest(ROOT) == repo_before, "Repository inputs changed during execution")
    artifacts = {path.relative_to(output).as_posix(): runner.sha256(path) for path in sorted(output.rglob("*"))
                 if path.is_file()}
    write(output / "summary.json", dict(schema_version=1, case_id=registration["case_id"], pilot_only=pilot_only,
          complete=not pilot_only and len(results) == 16, native_execution_verified=True, window_presented=False,
          snapshot_restored=True, author_ttm_ms=None, human_ttd_ms=None, ranking_allowed=False,
          cases=results, artifacts=artifacts))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--deps", type=Path, default=ROOT / ".deps")
    parser.add_argument("--pilot", action="store_true")
    args = parser.parse_args()
    run(args.work.resolve(), args.output.resolve(), args.deps.resolve(), pilot_only=args.pilot)


if __name__ == "__main__":
    main()
