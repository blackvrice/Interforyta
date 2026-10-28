"""Execute four Dashboard contracts, retain process provenance and verify captures."""
import argparse
import datetime
import json
import os
from pathlib import Path
import uuid

import run_experiment as runner
from verify_settings import FRAMEWORKS, read_rgb, write_png

CHECKS = {"D.loading", "D.ready", "D.cards-chart", "D.wide-layout", "D.bounded-top", "D.first-row",
          "D.bounded-end", "D.last-row", "D.select-last", "D.update-selected", "D.bounded-return-top",
          "D.offscreen-selection", "D.return-updated", "D.narrow-layout", "D.bounded-narrow",
          "D.light-theme", "D.error", "D.retry", "D.restore-wide"}
CAPTURES = {"wide-dark": (1440, 900), "end-dark": (1440, 900), "narrow-dark": (800, 900),
            "narrow-light": (800, 900), "error-light": (800, 900), "wide-light": (1440, 900)}


def validate_checks(data, framework, fixture):
    checks = data.get("checks", [])
    if (data.get("schema_version") != 1 or data.get("framework") != framework
            or data.get("complete") is not True or data.get("stage") != 11
            or len(checks) != len(CHECKS) or {c.get("id") for c in checks} != CHECKS
            or any(c.get("passed") is not True for c in checks)):
        raise ValueError("Missing, failed, duplicate or incomplete Dashboard checks")
    samples = data.get("row_samples", [])
    if len(samples) != 4 or any(s["model_count"] != fixture["list"]["count"] or
                               not 0 < s["submitted_or_realized_rows"] <= 20 for s in samples):
        raise ValueError("Unbounded or missing observed row samples")


def inspect_images(prefix, tokens):
    evidence = []
    for suffix, (width, height) in CAPTURES.items():
        png = Path(str(prefix) + "-" + suffix + ".png")
        source = png if png.exists() else png.with_suffix(".ppm")
        w, h, rgb = read_rgb(source)
        if (w, h) != (width, height):
            raise ValueError(f"{suffix}: expected {width}x{height}, got {w}x{h}")
        theme = tokens["dark" if suffix.endswith("dark") else "light"]
        probes = {"background": (width - 10, height - 10)}
        if not suffix.startswith("error"):
            probes["surface"] = (width - 40, 120)
            probes["accent"] = (265 if width >= 900 else 29, (176 if width >= 900 else 288) + 75)
        observed = {}
        for role, (x, y) in probes.items():
            pixel = "#" + rgb[(y * width + x) * 3:(y * width + x) * 3 + 3].hex()
            if pixel != theme[role].lower():
                raise ValueError(f"{suffix} {role}: {pixel} != {theme[role]}")
            observed[role] = {"xy": [x, y], "rgb": pixel}
        if source.suffix == ".ppm":
            write_png(png, w, h, rgb)
        evidence.append({"image": png.name, "size": [w, h], "sha256": runner.sha256(png),
                         "raw_sha256": runner.sha256(source), "probes": observed})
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
    fixture = json.loads((root / "fixtures/dashboard.json").read_text(encoding="utf-8"))
    tokens = json.loads((root / "fixtures/tokens.json").read_text(encoding="utf-8"))
    results = []
    for framework, short in FRAMEWORKS.items():
        prefix = output / short
        binary = (root / a.build / "benchmarks/competitors" / framework / a.configuration / f"gui_competitor_{short}.exe").resolve()
        args = ["--id", f"{output.name}-{short}", "--framework", framework, "--workload", "dashboard-framework-input-v1",
                "--configuration", a.configuration, "--timeout", "30", "--output", str(prefix) + "-run.json"]
        for key in ("compiler", "environment"):
            if getattr(a, key):
                args += ["--" + key, str(getattr(a, key))]
        code = runner.main(args + ["--", str(binary), "--verify-dashboard", str(prefix)])
        entry = {"framework": framework, "status": "failed", "receipt": prefix.name + "-run.json"}
        try:
            if code:
                raise ValueError("Framework process did not pass")
            checks_path = Path(str(prefix) + "-checks.json")
            data = json.loads(checks_path.read_text(encoding="utf-8"))
            validate_checks(data, framework, fixture)
            entry.update(status="passed", checks=len(data["checks"]), virtualization=data["virtualization"],
                         checks_sha256=runner.sha256(checks_path), row_samples=data["row_samples"], images=inspect_images(prefix, tokens))
        except (OSError, ValueError, KeyError) as e:
            entry["failure"] = str(e)
        results.append(entry)
    summary = {"schema_version": 1, "status": "passed" if all(r["status"] == "passed" for r in results) else "failed",
               "fixture_sha256": runner.sha256(root / "fixtures/dashboard.json"), "results": results,
               "scope": "Dashboard correctness; native Qt/ImGui and custom bounded Slint/RmlUi variants; no performance ranking, OS input or accessibility claim"}
    (output / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": summary["status"], "summary": str(output / "summary.json")}))
    return 0 if summary["status"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
