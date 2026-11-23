"""Run XML and HTML-like frontends through the existing native authoring oracle."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
import tempfile
from time import perf_counter_ns

import controlled_change as c2
from compare_complexity_diagnostics import capture, read, require, write
from phase3_markup import Diagnostic, lower, parse_style
import run_experiment as runner


ROOT = Path(__file__).resolve().parents[1]
SOURCES = ROOT / "prototypes/phase3-markup"
FIXTURE = ROOT / "fixtures/phase3-markup.json"


def replace_once(source, old, new):
    require(source.count(old) == 1, f"Registered edit anchor differs: {old}")
    return source.replace(old, new, 1)


def editor_reference(spec, text_color, surface):
    width, height = spec["size"]
    frames = []
    for index, selected in enumerate((spec["selected_before"], spec["selected_after"])):
        elements = [
            ("root", "canvas", [0, 0, width, height], "", None, surface["background"]),
            ("explorer", "label", [16, 16, 180, 32], "Explorer", None, surface["surface"]),
            ("select-camera", "button", [16, 64, 180, 32], "Camera", None, surface["accent"]),
            ("viewport", "label", [212, 16, 504, 508], "Viewport", None, surface["surface"]),
            ("inspector", "label", [732, 16, 212, 32], f"Inspector: {selected}", selected, surface["surface"]),
        ]
        nodes, paint = [], []
        for suffix, role, bounds, text, value, background in elements:
            name = f"editor.{suffix}"
            nodes.append(dict(id=name, role=role, bounds=bounds, text=text, value=value, enabled=True))
            paint.append(dict(node=name, op="fill_rect", bounds=bounds, color=background, text=""))
            if text:
                paint.append(dict(node=name, op="text", bounds=bounds, color=text_color, text=text))
        frames.append(dict(workload="editor", sequence=index, event=("initial", "select_camera")[index],
                           viewport=[width, height], nodes=nodes, paint=paint))
    return frames


def execute(executable, directory, variant, spec, stage, *, typed_editor=False):
    directory.mkdir()
    names = variant["views"]
    markup = [(SOURCES / name).read_text(encoding="utf-8") for name in names]
    style_name = variant["style"]
    style = (SOURCES / style_name).read_text(encoding="utf-8") if style_name else ""
    changed = stage in ("change", "known-fault", "recovery")
    if changed:
        change = c2.load_protocol()
        markup[1] = replace_once(markup[1], 'caption + " = "', f'{json.dumps(change["label_prefix"], ensure_ascii=False)} + caption + " = "')
        markup[1] = replace_once(markup[1], '"Update latency"', json.dumps(change["button_text"], ensure_ascii=False))
        width, height = change["button_size"]
        if style_name:
            style = replace_once(style, "180, 32", f"{width}, {height}")
        else:
            markup[1] = replace_once(markup[1], "180, 32", f"{width}, {height}")
    if stage == "known-fault":
        markup[1] = replace_once(markup[1], "string(amount)", "string(missing_metric)")
    style_only = stage == "style-color"
    palette_test = spec["style_experiment"]
    if style_only:
        style = replace_once(style, palette_test["from"], palette_test["to"])

    begin = perf_counter_ns()
    layouts, colors = parse_style(style_name, style) if style_name else ({}, {})
    generated = [lower(name, raw, html=variant["format"] == "html", layouts=layouts) for name, raw in zip(names, markup)]
    lowering_ns = perf_counter_ns() - begin
    paths = [directory / name for name in ("settings.gui", "dashboard.gui", "editor.gui")]
    for path, (text, _) in zip(paths, generated):
        path.write_text(text, encoding="utf-8", newline="\n")
    palette = directory / "text-colors.txt"
    palette.write_text("".join(f"{name} {value}\n" for name, value in sorted(colors.items())), encoding="utf-8", newline="\n")
    command = [executable, *paths, palette]
    if typed_editor:
        command.append("--typed-editor")
    receipt = capture(directory, "process", command, ROOT, None, timeout=15)
    evidence = dict(stage=stage, lowering_ns=lowering_ns, process_wall_ms=receipt["wall_ms"],
                    authored_bytes=sum(len(raw.encode("utf-8")) for raw in (*markup, style)),
                    generated_bytes=sum(path.stat().st_size for path in (*paths, palette)),
                    input_sha256={name: hashlib.sha256(raw.encode("utf-8")).hexdigest() for name, raw in zip(names, markup)},
                    style_sha256=hashlib.sha256(style.encode("utf-8")).hexdigest() if style_name else None,
                    generated_sha256={path.name: runner.sha256(path) for path in (*paths, palette)},
                    process_sha256=runner.sha256(directory / "process.json"))
    if stage == "known-fault":
        match = re.search(r"dashboard\.gui:(\d+):\d+: E_NAME:[^\r\n]*missing_metric", receipt["stderr"])
        require(receipt["exit_code"] != 0 and not receipt["stdout"] and match,
                "Known missing binding must fail before any frame is published")
        origin = generated[1][1][int(match[1]) - 1]
        require(origin.startswith(names[1] + ":"), "Generated binding diagnostic has no markup origin")
        return {**evidence, "verified_frames": 0, "diagnostic_origin": origin, "native_diagnostic": match[0]}

    require(receipt["exit_code"] == 0 and not receipt["stderr"], f"Phase 3 runtime failed: {receipt['stderr']}")
    result = json.loads(receipt["stdout"])
    expected = c2.reference("ast", changed)
    surface = read(ROOT / "fixtures/tokens.json")["dark"]
    color = palette_test["to"] if style_only else surface["text"]
    if style_only:
        for frame in expected["frames"]:
            for paint in frame["paint"]:
                if paint["op"] == "text" and paint["color"] == palette_test["from"]:
                    paint["color"] = color
    expected_run = {"authoring": expected, "editor": editor_reference(spec["editor"], color, surface)}
    if typed_editor:
        expected_run["editor_mode"] = "typed-cpp"
    c2.equal(result, expected_run,
             "Shared-runtime Settings/Dashboard/Editor recording differs")
    return {**evidence, "verified_frames": len(expected["frames"]) + len(result["editor"]),
            "recording_sha256": hashlib.sha256(receipt["stdout"].encode("utf-8")).hexdigest()}


def rejection_checks():
    probes = [
        (lambda: lower("test.xml", '<!DOCTYPE ui><ui/>'), "DTD"),
        (lambda: lower("test.html", '<ui><view name=a name=b></view></ui>', html=True), "Duplicate"),
        (lambda: lower("test.html", '<ui><view name=a></ui>', html=True), "closing tag"),
        (lambda: lower("test.xml", '<ui><view name="a"><button id="item" class="absent"/></view></ui>'), "Unknown layout class"),
        (lambda: parse_style("test.css", ".dark { color: red; }"), "Unsupported style"),
    ]
    for check, message in probes:
        try:
            check()
        except Diagnostic as error:
            require(message in str(error), "Frontend diagnostic differs")
        else:
            raise ValueError(f"Expected frontend rejection: {message}")
    return len(probes)


def run(executable, output):
    spec = read(FIXTURE)
    rejected = rejection_checks()
    output.mkdir(parents=True, exist_ok=False)
    results = {}
    for name, variant in spec["variants"].items():
        stages = list(spec["registered_stages"])
        if variant["style"]:
            stages.append("style-color")
        runs = {stage: execute(executable, output / f"{name}-{stage}", variant, spec, stage) for stage in stages}
        for left, right in (("baseline", "restore"), ("change", "recovery")):
            for key in ("input_sha256", "style_sha256", "generated_sha256", "recording_sha256"):
                require(runs[left][key] == runs[right][key], f"{name} did not reproduce {left} after edits")
        results[name] = runs
    # Exercise a C++-authored view in the same app/session contract without scoring it as another markup run.
    mixed = execute(executable, output / "mixed-typed-editor", spec["variants"][spec["mixed_typed_editor"]], spec,
                    "baseline", typed_editor=True)
    summary = dict(case_id=spec["case_id"], status="passed", executable_sha256=runner.sha256(executable),
                   source_base_commit=runner.git(ROOT, "rev-parse", "HEAD"), frontend_rejections=rejected,
                   verified_frames=sum(run["verified_frames"] for runs in results.values() for run in runs.values()),
                   ranked=False, human_ttm_ms=None, blind_ttd_ms=None, variants=results, mixed_typed_editor=mixed)
    write(output / "summary.json", summary)
    print(f"{len(results)} markup paths, {summary['verified_frames']} markup frames, "
          f"{mixed['verified_frames']} mixed-path frames, {rejected} frontend rejection checks")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--output", type=Path)
    group.add_argument("--check", action="store_true")
    args = parser.parse_args()
    try:
        if args.check:
            with tempfile.TemporaryDirectory() as scratch:
                return run(args.executable.resolve(strict=True), Path(scratch) / "run")
        return run(args.executable.resolve(strict=True), args.output.resolve())
    except (OSError, ValueError, TypeError, KeyError) as error:
        print(str(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
