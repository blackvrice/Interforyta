"""Verify both selected Phase 3 authoring paths and the Editor Viewport seam."""
import argparse
import copy
import json
from pathlib import Path
import re
import sys
import tempfile

from compare_complexity_diagnostics import capture, read, require, write
from controlled_change import equal, reference
from phase3_markup import lower, parse_style
from run_experiment import git, sha256, source_manifest
from run_phase3_markup import ROOT, SOURCES, replace_once
from verify_dsl_incremental import manifest_digest

DOCUMENTS = ("settings.xml", "dashboard-style.xml", "editor_docked.xml")


def prepare(output, style, *, invalid=False):
    layouts, colors = parse_style("theme.css", style)
    palette = output / "colors.txt"
    palette.write_text("".join(f"{key} {value}\n" for key, value in sorted(colors.items())), encoding="utf-8")
    paths, origins = [], []
    for name in DOCUMENTS:
        source = (SOURCES / name).read_text(encoding="utf-8")
        if invalid and name == "settings.xml":
            source = replace_once(source, 'value="volume"', 'value="username"')
        program, source_map = lower(name, source, layouts=layouts)
        path = output / name.replace(".xml", ".gui")
        path.write_text(program, encoding="utf-8", newline="\n")
        paths.append(path)
        origins.append(source_map)
    return palette, paths, origins


def execute(output, name, command):
    result = capture(output, name, command, ROOT, None, timeout=90)
    require(result["exit_code"] == 0 and not result["stderr"], f"{name} failed: {result['stderr']}")
    return json.loads(result["stdout"])


def node(frame, node_id):
    return next(item for item in frame["nodes"] if item["id"] == node_id)


def verify_frames(result):
    equal(result["authoring"], reference("ast", False), "Selected paths differ from the registered Settings/Dashboard oracle")
    settings = result["text_input"]
    equal([item["event"] for item in settings], ["empty", "composition_pending", "commit", "save"],
          "Incorrect Settings input workflow")
    equal([node(item, "settings.username")["value"] for item in settings], ["", "", "한글🙂", "한글🙂"],
          "Only committed UTF-16 may change Settings state")
    equal([node(item, "settings.save")["enabled"] for item in settings], [False, False, True, True],
          "Save state did not follow committed Settings input")
    saves = [node(item, "settings.save")["value"] for item in settings]
    equal(saves, [saves[0], saves[0], saves[0], saves[0] + 1], "Unexpected Settings Save count")

    dashboard = result["card_edits"]
    order = ("projects", "active-jobs", "completed", "latency")
    expected_orders = [order, order[::-1], order[-2::-1], (*order[-2::-1], order[-1])]
    expected_orders.extend([expected_orders[-1]] * 2)
    equal([item["event"] for item in dashboard],
          ["loading_to_ready", "reverse_cards", "remove_card", "insert_card", "resize_800", "switch_light"],
          "Incorrect dashboard list workflow")
    values = {"projects": 12, "active-jobs": 3, "completed": 48}
    latency = read(ROOT / "fixtures/authoring-component-change.json")["additional_card"]
    values["latency"] = latency["initial_value"]
    card_lists = [[item for item in frame["nodes"] if item["role"] == "metric"] for frame in dashboard]
    for cards, expected in zip(card_lists, expected_orders, strict=True):
        equal([(item["id"], item["value"]) for item in cards],
              [(f"dashboard.card.{key}", values[key]) for key in expected], "MetricCard identity/order/value differs")
    equal(dashboard[4]["viewport"][0], 800, "Dashboard width did not reach layout")
    require(len({item["bounds"][0] for item in card_lists[4]}) < len({item["bounds"][0] for item in card_lists[3]}),
            "Dashboard narrow grid did not reduce the column count")
    light_nodes = copy.deepcopy(dashboard[4]["nodes"])
    next(item for item in light_nodes if item["id"] == "dashboard.root")["value"] = False
    equal(dashboard[5]["nodes"], light_nodes, "Theme changed unrelated Dashboard node semantics")

    docking = result["docking"]
    equal([item["event"] for item in docking], ["initial", "select_camera", "move_dock", "resize_viewport", "detach", "reattach"],
          "Editor docking workflow differs")
    equal([next((item["bounds"] for item in frame["nodes"] if item["id"] == "editor.viewport"), None) for frame in docking],
          [[216, 144, 480, 296], [216, 144, 480, 296], [240, 144, 480, 296], [240, 144, 512, 296], None,
           [240, 144, 512, 296]], "Editor docking did not move, resize or detach the Viewport")
    for inspector in ("editor.scene.selection", "editor.preview.selection"):
        equal([node(frame, inspector)["bounds"][0] for frame in docking], [736, 736, 16, 16, 16, 16],
              "Reusable Inspector row did not dock")
        equal([node(frame, inspector)["value"] for frame in docking], ["Scene"] + ["Camera"] * 5,
              "Editor selection changed during docking")
    return sum(len(result[key]) for key in ("text_input", "card_edits", "docking")) + len(result["authoring"]["frames"])


def verify_diagnostics(executable, output, style):
    output.mkdir()
    palette, paths, origins = prepare(output, style, invalid=True)
    xml = capture(output, "xml-rejection", [executable, "--xml", palette, *paths], ROOT, None)
    typed = capture(output, "builder-rejection", [executable, "--invalid-builder"], ROOT, None)
    reports = {}
    for name, receipt, pattern in (
        ("xml", xml, r"settings\.gui:(\d+):(\d+): E_TYPE: control/metric value type differs"),
        ("builder", typed, r"selected_api_views\.cpp:(\d+):(\d+): E_TYPE: control/metric value type differs"),
    ):
        match = re.search(pattern, receipt["stderr"])
        require(receipt["exit_code"] != 0 and not receipt["stdout"] and match, f"{name} invalid binding was not rejected")
        line, column = map(int, match.groups())
        origin = origins[0][line - 1] if name == "xml" else f"selected_api_views.cpp:{line}:{column}"
        if name == "xml":
            xml_line = int(origin.split(":")[1])
            require('id="settings.volume"' in (SOURCES / DOCUMENTS[0]).read_text(encoding="utf-8").splitlines()[xml_line - 1],
                    "Rejected binding mapped to the wrong XML node")
        else:
            source_line = (SOURCES / "selected_api_views.cpp").read_text(encoding="utf-8").splitlines()[line - 1]
            require('{"value", ref(field)}' in source_line, "Rejected binding mapped to the wrong C++ property")
        reports[name] = dict(code="E_TYPE", origin=origin, node="settings.volume")
    return reports


def verify_viewport(executable, output, docking):
    path = output / "viewport-geometry.txt"
    stages = [docking[index] for index in (0, 2, 3, 4, 5)]
    lines = []
    for frame in stages:
        viewport = next((item for item in frame["nodes"] if item["id"] == "editor.viewport"), None)
        values = [*frame["viewport"], int(viewport is not None), *(viewport["bounds"] if viewport else [0] * 4)]
        lines.append(" ".join(map(str, values)))
    path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    modes = {}
    for mode in ("hardware", "warp"):
        result = execute(output, f"viewport-{mode}", [executable, mode, path])
        equal((result["mode"], result["resources_after_release"], result["pending_after_release"]),
              (mode, 0, 0), "Unexpected Viewport mode or outstanding resources")
        equal([stage["generation"] for stage in result["stages"]], [1, 1, 2, 3, 4], "Viewport generation differs")
        equal([stage["stale_rejected"] for stage in result["stages"]],
              [False, False, True, True, True], "Viewport accepted a retired target")
        equal([stage["target_pixels"] for stage in result["stages"]],
              [480 * 296, 480 * 296, 512 * 296, 0, 512 * 296], "Unexpected child target dimensions")
        equal([stage["shell_pixels"] for stage in result["stages"]], [960 * 540] * 5, "Unexpected shell dimensions")
        modes[mode] = dict(adapter=result["adapter"], stages=len(result["stages"]), retired_targets=3,
                           rgba_pixels=sum(stage["shell_pixels"] + stage["target_pixels"] for stage in result["stages"]))
    return modes


def source_inventory():
    def measure(text):
        return dict(nonblank_lines=sum(bool(line.strip()) for line in text.splitlines()), utf8_bytes=len(text.encode("utf-8")))

    sources = {name: measure((SOURCES / name).read_text(encoding="utf-8")) for name in (*DOCUMENTS, "theme.css")}
    cpp = (SOURCES / "selected_api_views.cpp").read_text(encoding="utf-8")
    parts = re.split(r"(?=^dsl::Program \w+\(\))", cpp, flags=re.MULTILINE)
    require(len(parts) == 4, "Selected C++ example inventory changed")
    sources.update({key: measure(part) for key, part in zip(("cpp_helpers", "cpp_settings", "cpp_dashboard", "cpp_editor"),
                                                          parts, strict=True)})
    return sources


def run(executable, output, viewport):
    output.mkdir(parents=True, exist_ok=False)
    manifest = source_manifest(ROOT)
    style = (SOURCES / "theme.css").read_text(encoding="utf-8")
    baseline_dir = output / "baseline"
    baseline_dir.mkdir()
    palette, paths, _ = prepare(baseline_dir, style)
    typed = execute(output, "builder", [executable, "--builder", palette])
    xml = execute(output, "xml", [executable, "--xml", palette, *paths])
    equal(typed, xml, "C++ Builder and XML/CSS diverged in the shared document runtime")
    count = verify_frames(xml)

    edited_dir = output / "style-edit"
    edited_dir.mkdir()
    from_color, to_color = "#182235", "#173d52"
    palette, paths, _ = prepare(edited_dir, replace_once(style, from_color, to_color))
    edited = execute(output, "xml-css-edit", [executable, "--xml", palette, *paths])
    edited_typed = execute(output, "builder-css-edit", [executable, "--builder", palette])
    expected = copy.deepcopy(xml)
    changes = 0
    for frames in (expected["authoring"]["frames"], expected["text_input"], expected["card_edits"], expected["docking"]):
        for frame in frames:
            for paint in frame["paint"]:
                if paint["op"] == "text" and paint["color"] == from_color:
                    paint["color"] = to_color
                    changes += 1
    require(changes > 0, "Registered stylesheet edit did not reach any frame")
    equal(edited, expected, "CSS edit changed unrelated output")
    equal(edited_typed, expected, "Builder token did not follow the same palette edit")

    diagnostics = verify_diagnostics(executable, output / "diagnostics", style)
    gpu = verify_viewport(viewport, output, xml["docking"]) if viewport else None
    require(source_manifest(ROOT) == manifest, "Selected API verification changed authored sources")
    evidence = {file.relative_to(output).as_posix(): sha256(file) for file in sorted(output.rglob("*")) if file.is_file()}
    write(output / "summary.json", dict(schema_version=1, task_id="P3-07", baseline_commit=git(ROOT, "rev-parse", "HEAD"),
        build_source_manifest_sha256=manifest_digest(manifest), executable_sha256=sha256(executable),
        viewport_executable_sha256=sha256(viewport) if viewport else None, frames_per_execution=count,
        frame_executions=4, css_text_records_changed_per_path=changes, diagnostics=diagnostics,
        viewport=gpu, authored_sources=source_inventory(), files_sha256=evidence))
    print(f"P3-07: {4 * count} frames across four authoring executions, {len(diagnostics)} rejected documents, "
          f"{sum(mode['stages'] for mode in (gpu or {}).values())} D3D12 Viewport stages")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--viewport", type=Path)
    output = parser.add_mutually_exclusive_group(required=True)
    output.add_argument("--check", action="store_true")
    output.add_argument("--output", type=Path)
    args = parser.parse_args()
    executable = args.executable.resolve(strict=True)
    viewport = args.viewport.resolve(strict=True) if args.viewport else None
    if args.check:
        with tempfile.TemporaryDirectory() as scratch:
            run(executable, Path(scratch) / "run", viewport)
    else:
        run(executable, args.output.resolve(), viewport)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
