"""Run Editor input/drag-drop acceptance and preserve source/binary/capture evidence."""
import argparse
import datetime
import json
import os
from pathlib import Path
import uuid

import run_experiment as runner
from verify_settings import FRAMEWORKS, read_rgb, write_png

CHECKS = {"E.size", "E.split", "E.tree", "E.placeholder", "E.console", "E.initial-receipts",
          "E.selection", "E.coordinates", "E.edit-binding", "E.switch-selection", "E.retain-edit",
          "E.shortcut", "E.toolbar-save", "E.cancel-drop", "E.reject-payload", "E.accept-drop",
          "E.repeat-drop", "E.light-theme", "E.final"}
CAPTURES = ("initial-dark", "selected-dark", "drop-dark", "final-light")


def validate_checks(data, framework):
    checks = data.get("checks", [])
    if (data.get("schema_version") != 1 or data.get("framework") != framework
            or data.get("complete") is not True or data.get("stage") != 15
            or len(checks) != len(CHECKS) or {c.get("id") for c in checks} != CHECKS
            or any(c.get("passed") is not True for c in checks)):
        raise ValueError("Missing, failed, duplicate or incomplete Editor checks")
    final = data.get("final", {})
    if final != {"saves": 3, "shown_saves": 3, "drops": 2, "source": "Cube", "target": "Scene", "parent": "Scene",
                 "selection": "Cube", "shown_selection": "Cube", "xyz": [2.5, 1, 0], "model_x": 2.5}:
        raise ValueError("Missing actual drop delivery receipts; initial parent alone is insufficient")


def inspect_images(prefix, tokens, fixture):
    evidence = []
    for suffix in CAPTURES:
        png = Path(str(prefix) + "-" + suffix + ".png")
        source = png if png.exists() else png.with_suffix(".ppm")
        width, height, rgb = read_rgb(source)
        if [width, height] != fixture["size"]:
            raise ValueError("Incorrect Editor capture size")
        theme = tokens["dark" if suffix.endswith("dark") else "light"]
        points = {"background": ([width - 10, height - 10], "background"),
                  "tree_surface": ([16, height - 40], "surface"),
                  "inspector_surface": ([width - 30, height - 40], "surface"),
                  "viewport_background": ([fixture["split"][0] + 30, 110], "background")}
        probes = {}
        for name, ((x, y), role) in points.items():
            observed = "#" + rgb[(y * width + x) * 3:(y * width + x) * 3 + 3].hex()
            if observed != theme[role].lower():
                raise ValueError(f"{suffix} {name}: {observed} != {theme[role]}")
            probes[name] = {"xy": [x, y], "rgb": observed}
        if source.suffix == ".ppm":
            write_png(png, width, height, rgb)
        evidence.append({"image": png.name, "size": [width, height], "sha256": runner.sha256(png),
                         "raw_sha256": runner.sha256(source), "probes": probes})
    return evidence


def main(argv=None):
    root = Path(__file__).resolve().parents[1]
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--build", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--configuration", default="Release")
    p.add_argument("--compiler")
    p.add_argument("--environment", type=Path)
    p.add_argument("--qt-prefix", type=Path)
    p.add_argument("--unique-run", action="store_true")
    a = p.parse_args(argv)
    output = (root / a.output).resolve()
    if a.unique_run:
        output /= datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ-") + uuid.uuid4().hex[:8]
    output.mkdir(parents=True, exist_ok=False)
    if a.qt_prefix:
        qt = a.qt_prefix.resolve()
        os.environ["PATH"] = str(qt / "bin") + os.pathsep + os.environ.get("PATH", "")
        os.environ["QT_PLUGIN_PATH"] = str(qt / "plugins")
        os.environ["QML2_IMPORT_PATH"] = str(qt / "qml")
    fixture = json.loads((root / "fixtures/editor.json").read_text(encoding="utf-8"))
    tokens = json.loads((root / "fixtures/tokens.json").read_text(encoding="utf-8"))
    results = []
    for framework, short in FRAMEWORKS.items():
        prefix = output / short
        binary = (root / a.build / "benchmarks/competitors" / framework / a.configuration / f"gui_competitor_{short}.exe").resolve()
        args = ["--id", f"{output.name}-{short}", "--framework", framework, "--workload", "editor-framework-input-v1",
                "--configuration", a.configuration, "--timeout", "30", "--output", str(prefix) + "-run.json"]
        for key in ("compiler", "environment"):
            if getattr(a, key):
                args += ["--" + key, str(getattr(a, key))]
        code = runner.main(args + ["--", str(binary), "--verify-editor", str(prefix)])
        entry = {"framework": framework, "status": "failed", "receipt": prefix.name + "-run.json"}
        try:
            if code:
                raise ValueError("Framework process did not pass")
            checks_path = Path(str(prefix) + "-checks.json")
            data = json.loads(checks_path.read_text(encoding="utf-8"))
            validate_checks(data, framework)
            entry.update(status="passed", checks=len(data["checks"]), drag_variant=data["drag_variant"],
                         final=data["final"], checks_sha256=runner.sha256(checks_path), images=inspect_images(prefix, tokens, fixture))
        except (OSError, ValueError, KeyError) as e:
            entry["failure"] = str(e)
        results.append(entry)
    summary = {"schema_version": 1, "status": "passed" if all(r["status"] == "passed" for r in results) else "failed",
               "fixture_sha256": runner.sha256(root / "fixtures/editor.json"), "results": results,
               "scope": "Fixed three panes; internal pointer drag/drop and key/text input; custom Slint gesture is separate from native variants; no docking, real GPU viewport, disk persistence, OS input or performance claim"}
    (output / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": summary["status"], "summary": str(output / "summary.json")}))
    return 0 if summary["status"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
