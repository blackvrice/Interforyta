"""Verify shared layout edits and retained Preview state in a nested Editor Shell."""
import argparse
import json
import os
from pathlib import Path
import re
import sys
import tempfile

from compare_complexity_diagnostics import capture, read, require, sha, write
from controlled_change import equal
from phase3_markup import lower, parse_style
from run_experiment import git, source_manifest
from run_phase3_designer import ROOT, SOURCES, write_source
from run_phase3_markup import replace_once
from verify_dsl_incremental import file_state, manifest_digest


FIXTURE = ROOT / "fixtures/phase3-nested-editor.json"
XML = SOURCES / "editor_nested.xml"
CSS = SOURCES / "editor_nested.css"
CPP = SOURCES / "nested_editor_properties.cpp"
NATIVE = SOURCES / "nested_editor.cpp"
TARGET = "gui_phase3_nested_editor"


def reference(surface, sequence, event, selected, prefix, row_size):
    elements = [
        ("editor.root", "canvas", [0, 0, 960, 540], "", None, "background"),
        ("editor.select-camera", "button", [16, 54, 176, 30], "Camera", None, "accent"),
        ("editor.select-scene", "button", [16, 96, 176, 30], "Scene", None, "accent"),
        ("editor.viewport", "label", [244, 180, 600, 300], "Viewport", None, "surface"),
        ("editor.scene.heading", "label", [244, 54, 224, 28], "Scene Inspector", None, "surface"),
        ("editor.scene.selection", "label", [244, 96, *row_size], prefix + selected, selected, "surface"),
        ("editor.preview.heading", "label", [568, 54, 224, 28], "Preview Inspector", None, "surface"),
        ("editor.preview.selection", "label", [568, 96, *row_size], prefix + selected, selected, "surface"),
    ]
    nodes, paint = [], []
    for node_id, role, bounds, text, value, color in elements:
        nodes.append(dict(id=node_id, role=role, bounds=bounds, text=text, value=value, enabled=True))
        paint.append(dict(node=node_id, op="fill_rect", bounds=bounds, text="", color=surface[color]))
        if text:
            paint.append(dict(node=node_id, op="text", bounds=bounds, text=text, color=surface["text"]))
    return dict(workload="editor", sequence=sequence, event=event, viewport=[960, 540], nodes=nodes, paint=paint)


def expected_frames(spec):
    definition, style = spec["definition"], spec["shared_style"]
    surface = read(ROOT / "fixtures/tokens.json")["dark"]
    stages = [
        ("initial", "Scene", "before", "before"),
        ("select_camera", "Camera", "before", "before"),
        ("definition", "Camera", "after", "before"),
        ("style", "Camera", "before", "after"),
        ("combined", "Camera", "after", "after"),
        ("select_scene", "Scene", "after", "after"),
        ("recovered", "Scene", "after", "before"),
    ]
    return [reference(surface, index, event, selected, definition[prefix], style[size])
            for index, (event, selected, prefix, size) in enumerate(stages)]


def check_diagnostic(recorded, lines, origins=None):
    equal(recorded["code"], "E_LAYOUT", "Shared layout failure code differs")
    calls = recorded["calls"]
    equal([call["name"] for call in calls], ["InspectorCard", "InspectorRow"], "Nested call stack differs")

    def resolve(line, anchor):
        require(type(line) is int and 1 <= line <= len(lines), "Diagnostic line outside source")
        require(anchor in lines[line - 1], f"Diagnostic points to the wrong line: {line}")
        return origins[line - 1] if origins is not None else f"{NATIVE.name}:{line}"

    if origins is not None:
        origin = resolve(recorded["line"], "layout: fixed(row_x, 96, 0, 40);")
        equal(origin, f"{CSS.name}:1", "Invalid layout lost its CSS origin")
        anchors = ('use InspectorCard("editor.scene"', "use InspectorRow(key, row_x);")
    else:
        origin = resolve(recorded["line"], "const auto bounds_at = location();")
        anchors = ('inspector_card(output, snapshot, properties, "editor.scene"', "inspector_row(output, env, properties, key")
    return dict(code=recorded["code"], origin=origin, calls=[
        dict(name=call["name"], origin=resolve(call["line"], anchor)) for call, anchor in zip(calls, anchors, strict=True)
    ])


def native_artifacts(build):
    directory = build / SOURCES.relative_to(ROOT)
    obj = directory / f"CMakeFiles/{TARGET}.dir/Release"
    paths = dict(properties_object=obj / "nested_editor_properties.cpp.obj", preview_object=obj / "nested_editor.cpp.obj",
                 executable=directory / f"Release/{TARGET}.exe",
                 shared_input=build / "prototypes/declarative-dsl/generated/authoring_input.hpp")
    states = {name: file_state(path) for name, path in paths.items()}
    require(all(states.values()), "An expected build artifact is missing")
    return states


def audit_build(output, workspace, cmake, ninja, edited_sources, baseline_frame, changed_frame, spec):
    workspace.mkdir(parents=True, exist_ok=False)
    output.mkdir()
    source, build = workspace / "src", workspace / "build"
    manifest = source_manifest(ROOT)
    for name, expected in manifest.items():
        path = source / name
        path.parent.mkdir(parents=True, exist_ok=True)
        data = (ROOT / name).read_bytes()
        require(sha(data) == expected, f"Working source changed while copying: {name}")
        path.write_bytes(data)
    equal(source_manifest(source), manifest, "Build source copy differs")

    env = {**os.environ, "VSLANG": "1033", "NINJA_STATUS": "[%f/%t] "}
    build_target = [cmake, "--build", build, "--config", "Release", "--parallel", "2", "--target", TARGET]
    executable = build / SOURCES.relative_to(ROOT) / f"Release/{TARGET}.exe"
    rows = []

    def execute(name, command):
        receipt = capture(output, name, command, source, env, timeout=90)
        require(receipt["exit_code"] == 0, f"{name} failed: {(receipt['stderr'] or receipt['stdout'])[-2500:]}")
        return receipt

    def verify_build(name, rebuild):
        before = native_artifacts(build)
        receipt = execute(name, build_target)
        after = native_artifacts(build)
        changed = sorted(key for key in before if before[key] != after[key])
        steps = re.findall(r"^\[\d+/\d+\] (.+)$", receipt["stdout"], re.MULTILINE)
        if rebuild:
            equal(changed, ["executable", "properties_object"], f"{name} touched unexpected native artifacts")
            require(len(steps) == 2 and any(step.rstrip().endswith("nested_editor_properties.cpp.obj") for step in steps)
                    and any(step.rstrip().endswith(f"{TARGET}.exe") for step in steps), f"Unexpected Ninja steps: {steps}")
        else:
            require(not changed and not steps and "ninja: no work to do." in receipt["stdout"],
                    f"{name} unexpectedly invalidated build artifacts")
        rows.append(dict(case=name, steps=steps, changed=changed, before=before, after=after))

    def verify_authored(name, expected):
        receipt = execute(name, [executable, "--authored"])
        require(not receipt["stderr"], f"Unexpected authored Preview stderr: {receipt['stderr']}")
        equal(json.loads(receipt["stdout"]), expected, f"{name} returned stale or incorrect C++ output")

    configured = execute("configure", [cmake, "-S", source, "-B", build, "-G", "Ninja Multi-Config",
                         f"-DCMAKE_MAKE_PROGRAM={ninja}", f"-DPython3_EXECUTABLE={sys.executable}",
                         "-DBUILD_TESTING=OFF", "-DGUI_BUILD_P3_MARKUP_STUDY=ON"])
    require("compiler identification is MSVC" in configured["stdout"], "Registered compiler must be MSVC")
    execute("bootstrap", build_target)
    verify_authored("baseline-preview", baseline_frame)

    for original, updated in edited_sources.items():
        (source / original.relative_to(ROOT)).write_bytes(updated.encode("utf-8"))
    verify_build("xml-css-edit", False)

    authored_path = source / CPP.relative_to(ROOT)
    authored = authored_path.read_bytes()
    cpp_literals = []
    for stage in ("before", "after"):
        prefix = json.dumps(spec["definition"][stage], ensure_ascii=False)
        width, height = spec["shared_style"][stage]
        cpp_literals.append(f"{{{prefix}, {{{width}, {height}}}}}")
    edited = replace_once(authored.decode("utf-8"), *cpp_literals)
    write_source(output, CPP.name, edited)
    authored_path.write_bytes(edited.encode("utf-8"))
    verify_build("cpp-edit", True)
    verify_authored("edited-preview", changed_frame)

    authored_path.write_bytes(authored)
    for original in edited_sources:
        (source / original.relative_to(ROOT)).write_bytes(original.read_bytes())
    verify_build("cpp-restore", True)
    verify_authored("restored-preview", baseline_frame)
    verify_build("restored-no-op", False)
    equal(source_manifest(source), manifest, "Build experiment did not restore the source copy")
    equal(source_manifest(ROOT), manifest, "Build experiment changed working sources")
    return dict(cases=rows, source_manifest_sha256=manifest_digest(manifest), verified_frames=3)


def run(executable, output, build_workspace=None, cmake=None, ninja=None):
    spec = read(FIXTURE)
    require(spec["protocol"] == "p3-nested-editor-style-v1", "Unknown nested Editor protocol")
    original_prefix, edited_prefix = [spec["definition"][stage] for stage in ("before", "after")]
    original_size, edited_size, invalid_size = [spec["shared_style"][stage] for stage in ("before", "after", "invalid")]
    xml_text, css_text = XML.read_text(encoding="utf-8"), CSS.read_text(encoding="utf-8")
    changed_xml = replace_once(xml_text, json.dumps(original_prefix), json.dumps(edited_prefix))

    def css_with(size):
        width, height = size
        return replace_once(css_text, f"96, {original_size[0]}, {original_size[1]}", f"96, {width}, {height}")

    changed_css = css_with(edited_size)
    variants = {
        "base": (xml_text, css_text), "definition": (changed_xml, css_text),
        "style": (xml_text, changed_css), "combined": (changed_xml, changed_css),
        "invalid": (changed_xml, css_with(invalid_size)), "recovered": (changed_xml, css_text),
    }
    output.mkdir(parents=True, exist_ok=False)
    generated, maps, paths = {}, {}, []
    for name, (markup, styles) in variants.items():
        layouts, _ = parse_style(CSS.name, styles)
        generated[name], maps[name] = lower(XML.name, markup, layouts=layouts)
        paths.append(write_source(output, f"{name}.gui", generated[name]))
    write_source(output, XML.name, changed_xml)
    write_source(output, CSS.name, changed_css)
    style_edits = [index for index, (before, after) in enumerate(
        zip(generated["base"].splitlines(), generated["style"].splitlines(), strict=True)) if before != after]
    equal([maps["style"][index] for index in style_edits], [f"{CSS.name}:1"], "Style edit changed unrelated lowered lines")

    frames = expected_frames(spec)
    diagnostics, changed_ids = {}, {}
    for mode, command in (("xml", [executable, *paths]), ("cpp", [executable, "--typed"])):
        receipt = capture(output, mode, command, ROOT, None, timeout=15)
        require(receipt["exit_code"] == 0 and not receipt["stderr"], f"{mode} Preview failed: {receipt['stderr']}")
        result = json.loads(receipt["stdout"])
        equal(result["frames"], frames, f"{mode} full Preview recordings differ")
        equal(result["retained"], frames[4], "A failed candidate replaced the live Preview")
        equal(result["retired_handles_rejected"], 4, "Retired input handle was accepted")
        for frame in result["frames"][2:5]:
            affected = [after["id"] for before, after in zip(frames[1]["nodes"], frame["nodes"], strict=True) if before != after]
            equal(affected, spec["affected_ids"], f"Wrong edit scope: {frame['event']}")
            changed_ids[frame["event"]] = affected
        if mode == "xml":
            diagnostics[mode] = check_diagnostic(result["rejection"], generated["invalid"].splitlines(), maps["invalid"])
        else:
            diagnostics[mode] = check_diagnostic(result["rejection"], NATIVE.read_text(encoding="utf-8").splitlines())

    audit = None
    if build_workspace is not None:
        audit = audit_build(output / "build", build_workspace, cmake, ninja, {XML: changed_xml, CSS: changed_css},
                            frames[1], dict(frames[4], sequence=1, event="select_camera"), spec)
    write(output / "summary.json", dict(
        protocol=spec["protocol"], parent_source_commit=git(ROOT, "rev-parse", "HEAD"),
        input_sha256={path.relative_to(ROOT).as_posix(): sha(path.read_bytes()) for path in (FIXTURE, XML, CSS, CPP, NATIVE)},
        verified_preview_frames=2 * len(frames), stable_ids=[node["id"] for node in frames[0]["nodes"]],
        changed_ids=changed_ids, style_lowering_lines_changed=len(style_edits), diagnostics=diagnostics,
        retired_handles_rejected_per_frontend=4, build_audit=audit,
        artifacts_sha256={path.relative_to(output).as_posix(): sha(path.read_bytes()) for path in sorted(output.rglob("*")) if path.is_file()},
    ))
    print(f"{spec['protocol']}: {2 * len(frames)} preview frames, 2 nested diagnostics, {len(spec['affected_ids'])} dependent rows"
          + (", 4 build checks" if audit else ""))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", required=True, type=Path)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--output", type=Path)
    mode.add_argument("--check", action="store_true")
    parser.add_argument("--build-workspace", type=Path)
    parser.add_argument("--cmake", default="cmake")
    parser.add_argument("--ninja", type=Path)
    args = parser.parse_args()
    if args.build_workspace is not None or args.ninja is not None:
        require(not args.check and args.build_workspace and args.ninja and os.name == "nt",
                "Build audit requires --output, --build-workspace, --ninja and an MSVC x64 shell")
        workspace, output = args.build_workspace.resolve(), args.output.resolve()
        require(workspace.is_relative_to(ROOT / "out") and not workspace.is_relative_to(output)
                and not output.is_relative_to(workspace), "Use a new build workspace under out and a separate output folder")
        run(args.executable.resolve(), output, workspace, args.cmake, args.ninja.resolve())
    elif args.check:
        with tempfile.TemporaryDirectory(prefix="gui-phase3-nested-") as directory:
            run(args.executable.resolve(), Path(directory) / "result")
    else:
        run(args.executable.resolve(), args.output.resolve())


if __name__ == "__main__":
    main()
