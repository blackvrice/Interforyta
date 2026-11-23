"""Measure the registered Editor Shell edit in an isolated MSVC/Ninja Release build."""
import argparse
import json
import os
from pathlib import Path
import platform
import re
import statistics
import sys
from time import perf_counter_ns

from compare_complexity_diagnostics import capture_process, require, sha, write
from controlled_change import equal
from phase3_designer import EditorDocument, from_xml, to_xml
from phase3_markup import lower
from run_experiment import git, source_manifest
from run_phase3_designer import FIXTURE, ROOT, editor_frames, registered_edits, replace_once
from verify_dsl_incremental import file_state, manifest_digest


PROTOCOL = "p3-editor-incremental-v1"
ROUNDS = 6
MARKUP = Path("prototypes/phase3-markup")
CPP = MARKUP / "editor_document.cpp"
XML = MARKUP / "editor.xml"
DESIGNER = "gui_phase3_designer"
HOST = "gui_phase3_markup"
DOCUMENT = "gui_phase3_editor"


def artifact_states(build):
    paths = dict(
        document_object=MARKUP / f"CMakeFiles/{DOCUMENT}.dir/Release/editor_document.cpp.obj",
        designer_object=MARKUP / f"CMakeFiles/{DESIGNER}.dir/Release/designer.cpp.obj",
        markup_object=MARKUP / f"CMakeFiles/{HOST}.dir/Release/main.cpp.obj",
        editor_library=MARKUP / f"Release/{DOCUMENT}.lib",
        designer_executable=MARKUP / f"Release/{DESIGNER}.exe",
        markup_executable=MARKUP / f"Release/{HOST}.exe",
        shared_authoring_input=Path("prototypes/declarative-dsl/generated/authoring_input.hpp"),
    )
    states = {name: file_state(build / path) for name, path in paths.items()}
    require(all(states.values()), "Registered native artifact missing")
    return states


def verify_build(receipt, before, after, rebuild):
    steps = re.findall(r"^\[\d+/\d+\] (.+)$", receipt["stdout"], re.MULTILINE)
    changed = {name for name in before if before[name] != after[name]}
    if rebuild:
        expected = [
            ("Building CXX object", "editor_document.cpp.obj"),
            ("Linking CXX static library", f"{DOCUMENT}.lib"),
            ("Linking CXX executable", f"{DESIGNER}.exe"),
            ("Linking CXX executable", f"{HOST}.exe"),
        ]
        require(len(steps) == len(expected) and all(
            any(step.startswith(prefix) and step.rstrip().endswith(name) for step in steps)
            for prefix, name in expected), f"Unexpected build steps: {steps}")
        equal(changed, {"document_object", "editor_library", "designer_executable", "markup_executable"},
              f"Wrong artifacts invalidated: {sorted(changed)}")
    else:
        require("ninja: no work to do." in receipt["stdout"] and not steps and not changed,
                f"Expected a no-op build, saw steps {steps} and changed artifacts {sorted(changed)}")
    return steps, sorted(changed)


def describe(values):
    return dict(samples=len(values), min_ms=min(values), median_ms=statistics.median(values), max_ms=max(values))


def run(workspace, output, cmake, ninja):
    workspace.mkdir(parents=True, exist_ok=False)
    output.mkdir(parents=True, exist_ok=False)
    source = workspace / "src"
    build = workspace / "build"
    manifest = source_manifest(ROOT)
    for name, digest in manifest.items():
        path = source / name
        path.parent.mkdir(parents=True, exist_ok=True)
        data = (ROOT / name).read_bytes()
        require(sha(data) == digest, f"Input changed during snapshot: {name}")
        path.write_bytes(data)
    equal(source_manifest(source), manifest, "Source snapshot differs")
    parent = git(ROOT, "rev-parse", "HEAD")
    require(parent, "Cannot resolve parent source commit")

    _, edit, move = registered_edits()
    _, selected_frame, edited_frame = editor_frames(edit, move)
    originals = {"xml": (source / XML).read_bytes(), "cpp": (source / CPP).read_bytes()}
    document = EditorDocument(from_xml(XML.name, originals["xml"].decode("utf-8")))
    document.apply(0, (edit, move))
    edited_cpp = replace_once(originals["cpp"].decode("utf-8"),
                              f"pc::Rect{{{', '.join(map(str, move.before))}}}",
                              f"pc::Rect{{{', '.join(map(str, move.after))}}}")
    edited_cpp = replace_once(edited_cpp, json.dumps(edit.before, ensure_ascii=False),
                              json.dumps(edit.after, ensure_ascii=False))
    edits = {"xml": to_xml(document.nodes).encode("utf-8"), "cpp": edited_cpp.encode("utf-8")}
    for mode, filename in (("xml", XML.name), ("cpp", CPP.name)):
        (output / filename).write_bytes(edits[mode])

    env = {**os.environ, "VSLANG": "1033", "NINJA_STATUS": "[%f/%t] "}
    config = [cmake, "-S", source, "-B", build, "-G", "Ninja Multi-Config", "-DBUILD_TESTING=OFF",
              "-DGUI_BUILD_P3_MARKUP_STUDY=ON", f"-DCMAKE_MAKE_PROGRAM={ninja}", f"-DPython3_EXECUTABLE={sys.executable}"]
    native_build = [cmake, "--build", build, "--config", "Release", "--parallel", "2", "--target", DESIGNER, HOST]
    binary = build / MARKUP / f"Release/{DESIGNER}.exe"
    receipts, samples, controls = {}, [], []

    def process(name, command):
        receipt = capture_process(name, command, source, env, timeout=90)
        receipts[name] = receipt
        details = (receipt["stderr"] or receipt["stdout"])[-3000:]
        require(receipt["exit_code"] == 0, f"{name} failed: {details}")
        return receipt

    def preview(name, command, expected):
        receipt = process(name, command)
        elapsed = perf_counter_ns()
        require(not receipt["stderr"], f"Unexpected Preview stderr: {receipt['stderr']}")
        recording = json.loads(receipt["stdout"])
        equal(recording["frame"], expected, f"{name} recorded stale or different output")
        require(type(recording["ready_ns"]) is int and recording["ready_ns"] >= 0, "Invalid native Preview timing")
        return receipt, elapsed, recording["ready_ns"]

    def check_noop(name):
        before = artifact_states(build)
        receipt = process(name, native_build)
        verify_build(receipt, before, artifact_states(build), rebuild=False)
        controls.append(dict(name=name, wall_ms=receipt["wall_ms"]))

    def trial(round_number, mode, stage, contents, expected):
        tag = f"r{round_number}-{mode}-{stage}"
        path = source / (XML if mode == "xml" else CPP)
        require(path.read_bytes() != contents, f"Expected a real source change: {tag}")
        before = artifact_states(build)
        path.write_bytes(contents)
        start = perf_counter_ns()
        preview_command = [binary, "--preview"]
        lower_ms = None
        if mode == "xml":
            lowered, _ = lower(XML.name, path.read_text(encoding="utf-8"))
            lowered_path = workspace / "editor.gui"
            lowered_path.write_bytes(lowered.encode("utf-8"))
            preview_command.append(lowered_path)
            lower_ms = (perf_counter_ns() - start) / 1e6
        else:
            build_receipt = process(f"{tag}-build", native_build)

        receipt, ready, native_ns = preview(f"{tag}-preview", preview_command, expected)
        if mode == "xml":
            build_receipt = process(f"{tag}-build-audit", native_build)
        after = artifact_states(build)
        steps, changed = verify_build(build_receipt, before, after, rebuild=mode == "cpp")
        samples.append(dict(round=round_number, mode=mode, stage=stage, saved_source_sha256=sha(contents),
                            xml_lower_and_stage_ms=lower_ms, native_build_ms=build_receipt["wall_ms"] if mode == "cpp" else None,
                            build_receipt=build_receipt["stage"], build_steps=steps, changed_artifacts=changed,
                            before=before, after=after, preview_receipt=receipt["stage"], native_preview_ms=native_ns / 1e6,
                            preview_process_ms=receipt["wall_ms"], save_to_preview_recording_ms=(ready - start) / 1e6))

    try:
        configured = process("configure", config)
        require("compiler identification is MSVC" in configured["stdout"], "Registered compiler must be MSVC")
        process("bootstrap-build", native_build)
        baseline_gui = workspace / "editor.gui"
        baseline_gui.write_bytes(lower(XML.name, originals["xml"].decode("utf-8"))[0].encode("utf-8"))
        preview("bootstrap-cpp", [binary, "--preview"], selected_frame)
        preview("bootstrap-xml", [binary, "--preview", baseline_gui], selected_frame)
        check_noop("warm-no-op")
        for round_number in range(1, ROUNDS + 1):
            modes = ("xml", "cpp") if round_number % 2 else ("cpp", "xml")
            for mode in modes:
                trial(round_number, mode, "edit", edits[mode], edited_frame)
                trial(round_number, mode, "restore", originals[mode], selected_frame)
            print(f"{PROTOCOL}: pair {round_number}/{ROUNDS} verified", flush=True)
        check_noop("final-no-op")
        equal(source_manifest(source), manifest, "Experiment did not restore snapshot source")
        equal(source_manifest(ROOT), manifest, "Experiment changed working source")
    finally:
        write(output / "receipts.json", receipts)

    groups = {}
    for mode in ("xml", "cpp"):
        for stage in ("edit", "restore"):
            group = [row for row in samples if row["mode"] == mode and row["stage"] == stage]
            groups[f"{mode}-{stage}"] = {
                key: describe([row[key] for row in group]) if group[0][key] is not None else None
                for key in ("save_to_preview_recording_ms", "xml_lower_and_stage_ms", "native_build_ms",
                            "preview_process_ms", "native_preview_ms")
            }
    write(output / "summary.json", dict(
        protocol=PROTOCOL, parent_source_commit=parent, source_manifest_sha256=manifest_digest(manifest),
        edit_fixture_sha256=sha(FIXTURE.read_bytes()), platform=platform.platform(),
        build_configuration="MSVC x64 Ninja Multi-Config Release", rounds=ROUNDS, verified_frames=len(samples) + 2,
        original_source_unchanged=True, ranking_allowed=False, controls=controls, statistics=groups, samples=samples,
        evidence_sha256={path.name: sha(path.read_bytes()) for path in sorted(output.iterdir())},
    ))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workspace", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--cmake", default="cmake")
    parser.add_argument("--ninja", type=Path, required=True)
    args = parser.parse_args()
    workspace, output = args.workspace.resolve(), args.output.resolve()
    require(os.name == "nt", "Use an MSVC x64 Developer shell on Windows")
    require(workspace.is_relative_to((ROOT / "out").resolve()), "Experiment workspace must stay in GraphicsUI/out")
    require(not output.is_relative_to(workspace) and not workspace.is_relative_to(output), "Use disjoint output and workspace paths")
    run(workspace, output, args.cmake, args.ninja.resolve())


if __name__ == "__main__":
    main()
