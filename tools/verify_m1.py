"""Verify one M1 host with immutable process/check/image/component evidence."""
import argparse
import json
import os
import struct
from pathlib import Path

import run_experiment as runner
from verify_settings import FRAMEWORKS, read_rgb, write_png

CHECKS = {"M.variant", "M.loading", "M.font", "M.cards", "M.components", "M.spacing", "M.initial-binding",
          "M.wide-layout", "M.model-update", "M.render-update", "M.bounded-list", "M.selection",
          "M.narrow-window", "M.narrow-layout", "M.narrow-binding", "M.light", "M.error", "M.retry", "M.restore"}
COMPONENTS = {"qt-quick": "MetricCard.qml", "slint": "metric-card.slint", "dear-imgui": "metric_card.hpp", "rmlui": "metric_card.hpp"}
CAPTURES = {"wide-dark": (1440, 900), "bound-dark": (1440, 900), "narrow-dark": (800, 900),
            "narrow-light": (800, 900), "error-light": (800, 900), "wide-light": (1440, 900)}


def validate_checks(data, framework):
    checks = data.get("checks", [])
    if (data.get("schema_version") != 1 or data.get("framework") != framework or data.get("complete") is not True
            or data.get("stage") != 9 or len(checks) != len(CHECKS) or {c.get("id") for c in checks} != CHECKS
            or any(c.get("passed") is not True for c in checks)):
        raise ValueError("Missing, duplicate, failed or incomplete M1 checks")
    if data.get("final") != {"latency_ms": 42, "body_px": 18, "medium_px": 20, "component_instances": 4, "selected": 99999}:
        raise ValueError("M1 final binding/design values differ from protocol")


def inspect_images(prefix, tokens):
    result = []
    for suffix, (width, height) in CAPTURES.items():
        png = Path(str(prefix) + "-" + suffix + ".png")
        source = png if png.exists() else png.with_suffix(".ppm")
        w, h, pixels = read_rgb(source)
        if (w, h) != (width, height):
            raise ValueError("M1 capture size mismatch")
        theme = tokens["dark" if suffix.endswith("dark") else "light"]
        probes = {"background": ([w - 10, h - 10], theme["background"])}
        if not suffix.startswith("error"):
            probes["surface"] = ([w - 40, 120], theme["surface"])
            probes["accent"] = ([273 if w == 1440 else 29, (180 if w == 1440 else 236) + 75], "#a778ed")
        observed = {}
        for key, ((x, y), expected) in probes.items():
            rgb = "#" + pixels[(y * w + x) * 3:(y * w + x) * 3 + 3].hex()
            if rgb != expected:
                raise ValueError(f"{suffix} {key}: {rgb} != {expected}")
            observed[key] = {"xy": [x, y], "rgb": rgb}
        if source.suffix == ".ppm":
            write_png(png, w, h, pixels)
        result.append({"capture": suffix, "path": str(png), "sha256": runner.sha256(png), "probes": observed})
    return result


def validate_evidence(path):
    data = json.loads(path.read_text(encoding="utf-8"))
    if data.get("status") != "passed" or len(data.get("images", [])) != 6:
        raise ValueError("Complete passing M1 evidence required")
    for key in ("ui_receipt", "checks_path", "component_path"):
        if runner.sha256(Path(data[key])) != data[key + "_sha256"]:
            raise ValueError("M1 evidence artifact modified: " + key)
    validate_checks(json.loads(Path(data["checks_path"]).read_text(encoding="utf-8")), data["framework"])
    receipt = json.loads(Path(data["ui_receipt"]).read_text(encoding="utf-8"))
    if receipt["status"] != "passed" or receipt["source_changed_during_run"] or receipt["executable_changed_during_run"]:
        raise ValueError("Invalid M1 UI process receipt")
    if receipt["command"][-2] != "--verify-m1" or receipt["framework"] != data["framework"]:
        raise ValueError("Evidence did not execute the M1 mode")
    if len({item["path"] for item in data["images"]}) != 6 or {item.get("capture") for item in data["images"]} != set(CAPTURES):
        raise ValueError("Duplicate/missing M1 capture")
    for item in data["images"]:
        if runner.sha256(Path(item["path"])) != item["sha256"]:
            raise ValueError("M1 capture modified")
        header = Path(item["path"]).read_bytes()[:24]
        if header[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", header[16:24]) != CAPTURES[item["capture"]]:
            raise ValueError("M1 image dimensions differ from accepted capture")
    return data


def main(argv=None):
    root = Path(__file__).resolve().parents[1]
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--framework", required=True, choices=list(FRAMEWORKS))
    p.add_argument("--binary", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--qt-prefix", type=Path)
    p.add_argument("--configuration", default="Release")
    a = p.parse_args(argv)
    output = a.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    prefix = output / FRAMEWORKS[a.framework]
    if a.qt_prefix:
        qt = a.qt_prefix.resolve()
        os.environ["PATH"] = str(qt / "bin") + os.pathsep + os.environ.get("PATH", "")
        os.environ["QT_PLUGIN_PATH"] = str(qt / "plugins")
        os.environ["QML2_IMPORT_PATH"] = str(qt / "qml")
    receipt_path = output / "ui-run.json"
    code = runner.main(["--id", output.name + "-m1-" + a.framework, "--framework", a.framework,
        "--workload", "m1-dashboard-v1", "--configuration", a.configuration, "--compiler", "MSVC-19.44", "--timeout", "30",
        "--environment", str(root / "benchmarks/results/environments/windows-2026-10-27-hardware.json"),
        "--output", str(receipt_path), "--", str(a.binary.resolve()), "--verify-m1", str(prefix)])
    data = {"schema_version": 1, "status": "failed", "framework": a.framework}
    try:
        if code:
            raise ValueError("M1 UI process failed")
        checks_path = Path(str(prefix) + "-checks.json")
        checks = json.loads(checks_path.read_text(encoding="utf-8"))
        validate_checks(checks, a.framework)
        component = root / "benchmarks/competitors" / a.framework / COMPONENTS[a.framework]
        if "MetricCard" not in component.read_text(encoding="utf-8"):
            raise ValueError("Extracted MetricCard source missing")
        images = inspect_images(prefix, json.loads((root / "fixtures/tokens.json").read_text(encoding="utf-8")))
        data.update(status="passed", ui_receipt=str(receipt_path), ui_receipt_sha256=runner.sha256(receipt_path),
            checks_path=str(checks_path), checks_path_sha256=runner.sha256(checks_path),
            component_path=str(component), component_path_sha256=runner.sha256(component), images=images)
    except (OSError, ValueError, KeyError) as error:
        data["failure"] = str(error)
    path = output / "evidence.json"
    with path.open("x", encoding="utf-8") as stream:
        json.dump(data, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    print(json.dumps({"status": data["status"], "evidence": str(path)}))
    return 0 if data["status"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
