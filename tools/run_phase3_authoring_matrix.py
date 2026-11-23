"""Run the same Phase 3 authoring and recovery tasks through candidates A–G."""
import argparse
import json
from pathlib import Path
from statistics import median
import tempfile
from time import perf_counter_ns

import controlled_change as c2
from compare_complexity_diagnostics import capture, read, require, sha, write
from phase3_markup import lower, parse_style
from run_experiment import git, source_manifest
from run_phase3_designer import ROOT, SOURCES, write_source
import run_phase3_markup as markup
import run_phase3_nested_editor as editor
from verify_dsl_incremental import manifest_digest


FIXTURE = ROOT / "fixtures/phase3-authoring-matrix.json"
STYLE = ROOT / "prototypes/hybrid-cpp-style/default.gstyle"
TEXT_INPUTS = {
    "B": ("editor_nested.gui", None),
    "D": ("editor_nested_inline.xml", None),
    "E": ("editor_nested.xml", "editor_nested.css"),
    "F": ("editor_nested.html", "editor_nested.css"),
}
MARKUP_MODES = {"D": "xml-cpp", "E": "xml-css-cpp", "F": "html-css-like", "G": "xml-css-cpp"}
REVISIONS = {
    "base": ("before", "before"), "definition": ("after", "before"), "style": ("before", "after"),
    "combined": ("after", "after"), "invalid": ("after", "invalid"), "recovered": ("after", "before"),
}


def input_files(output, candidate, spec):
    output.mkdir()
    if candidate == "C":
        template = STYLE.read_text(encoding="utf-8")
        files = []
        for stage, (_, style) in REVISIONS.items():
            width, height = spec["shared_style"][style]
            text = markup.replace_once(template, "}\ntheme dark",
                f"  nested_counter_width: {width};\n  nested_counter_height: {height};\n}}\ntheme dark")
            files.append(write_source(output, f"{stage}.gstyle", text))
        return files, {}, None

    filename, style_name = TEXT_INPUTS[candidate]
    source = (SOURCES / filename).read_text(encoding="utf-8")
    sheet = (SOURCES / style_name).read_text(encoding="utf-8") if style_name else source
    old_prefix = json.dumps(spec["definition"]["before"])
    old_size = ", ".join(map(str, spec["shared_style"]["before"]))
    paths, source_maps, lowering_ns = [], {}, {}
    for stage, (prefix, style) in REVISIONS.items():
        authored = markup.replace_once(source, old_prefix, json.dumps(spec["definition"][prefix]))
        size = ", ".join(map(str, spec["shared_style"][style]))
        if style_name is None:
            authored = markup.replace_once(authored, f"96, {old_size}", f"96, {size}")
        start = perf_counter_ns()
        if candidate == "B":
            generated = authored
            origins = [f"{filename}:{line}" for line, _ in enumerate(authored.splitlines(), 1)]
        else:
            layouts = {}
            if style_name:
                edited_sheet = markup.replace_once(sheet, f"96, {old_size}", f"96, {size}")
                layouts, _ = parse_style(style_name, edited_sheet)
            generated, origins = lower(filename, authored, layouts=layouts, html=candidate == "F")
            lowering_ns[stage] = perf_counter_ns() - start
        source_maps[stage] = origins
        paths.append(write_source(output, f"{stage}.gui", generated))
    return paths, source_maps, lowering_ns or None


def verify_diagnostic(candidate, result, files, maps):
    code, line, calls, message = (result[key] for key in ("code", "line", "calls", "message"))
    if candidate == "A":
        c2.equal((code, line, calls, message), ("E_LAYOUT", 0, [], "Invalid builder bounds"), "Builder rejection differs")
        return dict(code=code, source=None, calls=[], message=message)
    if candidate == "C":
        c2.equal((code, calls, message), ("E_STYLE_RANGE", [], "invalid layout.nested_counter_width"), "Hybrid rejection differs")
        text = files[4].read_text(encoding="utf-8").splitlines()
        require(type(line) is int and 1 <= line <= len(text) and "nested_counter_width: 0" in text[line - 1],
                "Hybrid diagnostic does not point to the invalid shared metric")
        return dict(code=code, source=f"{files[4].name}:{line}", calls=[], message=message)

    mapped = maps["invalid"]
    text = files[4].read_text(encoding="utf-8").splitlines()

    def origin(number, anchor):
        require(type(number) is int and 1 <= number <= len(text) and anchor in text[number - 1],
                "Diagnostic location does not match the rejected expression or component call")
        return mapped[number - 1]

    c2.equal((code, message), ("E_LAYOUT", "invalid resulting bounds"), "Nested layout diagnostic differs")
    c2.equal([call["name"] for call in calls], ["InspectorCard", "InspectorRow"], "Nested component stack differs")
    source = origin(line, "fixed(row_x, 96, 0, 40)")
    expected_file, expected_css = TEXT_INPUTS["E" if candidate == "G" else candidate]
    c2.equal(source.split(":")[0], expected_css or expected_file, "Diagnostic points to wrong authoring input")
    call_sources = [origin(call["line"], anchor) for call, anchor in zip(
        calls, ('use InspectorCard("editor.scene"', "use InspectorRow(key, row_x)"), strict=True)]
    require(all(location.split(":")[0] == expected_file for location in call_sources), "Component call lost its source file")
    return dict(code=code, source=source, calls=call_sources, message=message)


def verify_list(trace, events):
    dashboard = {frame["event"]: frame for frame in trace["frames"] if frame["workload"] == "dashboard"}
    keys = [[node["id"] for node in dashboard[event]["nodes"] if node["role"] == "metric"] for event in events]
    initial, reversed_ids, absent, recovered = keys
    require(len(initial) == 4 and len(set(initial)) == 4 and initial[::-1] == reversed_ids and absent == []
            and recovered == reversed_ids, "Dashboard stable IDs, reorder, unmount or recovery differs")
    return dict(zip(events, keys, strict=True))


def run(executables, output):
    registered = read(FIXTURE)
    candidates = list("ABCDEFG")
    require(registered["protocol"] == "p3-authoring-matrix-v1" and registered["candidates"] == candidates
            and registered["rounds"] == 3 and registered["ranking_allowed"] is False, "Unknown authoring matrix")
    nested_spec = read(editor.FIXTURE)
    expected = editor.expected_frames(nested_spec)
    c2.equal([frame["event"] for frame in expected], registered["editor_stages"], "Registered stages differ")
    output.mkdir(parents=True, exist_ok=False)
    inputs = output / "editor-inputs"
    inputs.mkdir()
    inputs_by_candidate = {key: input_files(inputs / key, key, nested_spec) for key in ("B", "C", "D", "E", "F")}
    results = {key: dict(runs=[], diagnostics=None, lowering_ns=None) for key in candidates}
    for index in range(registered["rounds"]):
        round_dir = output / f"editor-round-{index + 1}"
        round_dir.mkdir()
        # Rotate the process order without changing the edit order inside each live Preview.
        offset = index * 2
        for key in candidates[offset:] + candidates[:offset]:
            files, maps, lowering_ns = inputs_by_candidate.get("E" if key == "G" else key, ([], {}, None))
            if key == "A":
                command = [executables["builder"]]
            elif key == "C":
                command = [executables["hybrid"], *files]
            elif key == "G":
                typed_paths = {1, 3, 5}
                stages = [inputs / f"typed-only-{position}.gui" if position in typed_paths else path
                          for position, path in enumerate(files)]
                require(not any(stages[position].exists() for position in typed_paths), "Typed-only stage must come from C++")
                command = [executables["nested"], "--mixed", *stages]
            else:
                command = [executables["nested"], *files]
            receipt = capture(round_dir, key, command, ROOT, None, timeout=15)
            require(receipt["exit_code"] == 0 and not receipt["stderr"], f"Candidate {key} failed: {receipt['stderr']}")
            observation = json.loads(receipt["stdout"])
            c2.equal(observation["frames"], expected, f"{key} emitted different editor frames")
            c2.equal(observation["retained"], expected[4], f"{key} published a rejected candidate")
            c2.equal(observation["retired_handles_rejected"], 4, f"{key} accepted a retired input handle")
            timings = observation["stage_ns"]
            require(set(timings) == set(registered["measured_stages"])
                    and all(type(value) is int and value >= 0 for value in timings.values()), "Invalid application timings")
            diagnostic = verify_diagnostic(key, observation["rejection"], files, maps)
            row = results[key]
            if row["diagnostics"] is not None:
                c2.equal(diagnostic, row["diagnostics"], "Diagnostic changed between rounds")
            row.update(diagnostics=diagnostic, lowering_ns=lowering_ns)
            row["runs"].append(dict(round=index + 1, stage_ns=timings, process_wall_ms=receipt["wall_ms"]))

    dashboards = {}
    for key, label, backend in (("A", "c2_builder", "builder"), ("B", "c2_dsl", "ast"), ("C", "c2_hybrid", "hybrid")):
        receipt = capture(output, f"{key}-c2", [executables[label]], ROOT, None, timeout=15)
        require(receipt["exit_code"] == 0, f"{key} Settings/Dashboard failed: {receipt['stderr']}")
        trace = json.loads(receipt["stdout"])
        c2.validate_recording(trace, receipt["stderr"], backend, False)
        dashboards[key] = dict(verified_frames=len(trace["frames"]), flat_editor_frames=0,
                               list_ids=verify_list(trace, registered["dashboard_list_events"]))

    markup_spec = read(markup.FIXTURE)
    for key, mode in MARKUP_MODES.items():
        target = output / f"{key}-c2"
        target.mkdir()
        variant = markup_spec["variants"][mode]
        stages = {}
        for stage in markup_spec["registered_stages"]:
            stages[stage] = markup.execute(executables["markup"], target / stage, variant, markup_spec, stage, typed_editor=key == "G")
        for left, right in (("baseline", "restore"), ("change", "recovery")):
            for field in ("input_sha256", "generated_sha256", "recording_sha256"):
                c2.equal(stages[left][field], stages[right][field], f"{key} did not restore {left}")
        trace = json.loads(read(target / "baseline/process.json")["stdout"])["authoring"]
        flat = 2 * sum(info["verified_frames"] > 0 for info in stages.values())
        dashboards[key] = dict(verified_frames=sum(info["verified_frames"] for info in stages.values()) - flat,
                               flat_editor_frames=flat, list_ids=verify_list(trace, registered["dashboard_list_events"]),
                               edit_failure=stages["known-fault"]["diagnostic_origin"], stages=stages)

    for row in results.values():
        row["median_stage_us"] = {stage: median(sample["stage_ns"][stage] for sample in row["runs"]) / 1000
                                  for stage in registered["measured_stages"]}
    manifest = source_manifest(ROOT)
    write(output / "summary.json", dict(
        protocol=registered["protocol"], parent_source_commit=git(ROOT, "rev-parse", "HEAD"),
        source_manifest_sha256=manifest_digest(manifest), fixture_sha256=sha(FIXTURE.read_bytes()),
        nested_fixture_sha256=sha(editor.FIXTURE.read_bytes()), ranking_allowed=False, editor=results, dashboards=dashboards,
        editor_frames=registered["rounds"] * len(candidates) * len(expected),
        settings_dashboard_frames=sum(row["verified_frames"] for row in dashboards.values()),
        supplemental_flat_editor_frames=sum(row["flat_editor_frames"] for row in dashboards.values()),
        nested_rejections=registered["rounds"] * len(candidates), markup_rejections=len(MARKUP_MODES),
        artifacts_sha256={path.relative_to(output).as_posix(): sha(path.read_bytes())
                          for path in sorted(output.rglob("*")) if path.is_file()},
    ))
    print(f"{registered['protocol']}: 7 candidates, 147 common Editor frames, 342 Settings/Dashboard frames, 25 rejections")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    names = ("builder", "hybrid", "nested", "markup", "c2-builder", "c2-dsl", "c2-hybrid")
    for name in names:
        parser.add_argument(f"--{name}", type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--output", type=Path)
    mode.add_argument("--check", action="store_true")
    args = parser.parse_args()
    executables = {name.replace("-", "_"): getattr(args, name.replace("-", "_")).resolve(strict=True) for name in names}
    if args.check:
        with tempfile.TemporaryDirectory(prefix="gui-phase3-matrix-") as directory:
            run(executables, Path(directory) / "result")
    else:
        run(executables, args.output.resolve())


if __name__ == "__main__":
    main()
