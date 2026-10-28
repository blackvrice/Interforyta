"""Collect R2 list input dispatch and state/geometry observations; preserve warmups and failed runs."""
import argparse
import csv
import json
import math
import os
from pathlib import Path
import sys

import run_experiment as runner
from runtime_startup import distribution
from verify_settings import FRAMEWORKS, read_rgb, write_png

ROOT = Path(__file__).resolve().parents[1]
OPERATIONS = ["scroll_end", "select_last", "update_selected", "scroll_top", "select_top"]


def schedule(frameworks, counts, rounds):
    return [(r + 1, f, count) for r in range(rounds)
            for f in frameworks[r % 4:] + frameworks[:r % 4]
            for count in (counts if r % 2 == 0 else list(reversed(counts)))]


def finite(value):
    return isinstance(value, (float, int)) and not isinstance(value, bool) and math.isfinite(value)


def validate(data, framework, count, pilot):
    warmup, samples = (2, 3) if pilot else (30, 300)
    total = warmup + samples
    expected = dict(schema_version=1, case_id="r2-list-request-observed-v1", framework=framework,
        complete=True, count=count, pilot=pilot, warmup_cycles=warmup, sample_cycles=samples,
        final_version=total, width=1440, height=900, body_px=18, columns=4, medium_px=20,
        viewport_height=400, row_height=40, gpu_ms=None, cpu_frame_ms=None, input_to_display_ms=None)
    rows = data.get("samples", [])
    if count not in (10000, 100000) or any(k not in data or data[k] != v for k, v in expected.items()) or len(rows) != total * 5:
        raise ValueError("Incomplete/wrong R2 workload metadata or sample count")
    for i, row in enumerate(rows):
        cycle, operation = divmod(i, 5)
        if (row.get("cycle") != cycle or row.get("operation") != OPERATIONS[operation]
                or row.get("warmup") is not (cycle < warmup) or not 1 <= row.get("rows", 0) <= 20
                or not 0 <= row.get("first", -1) <= row.get("last", -1) < count or row.get("ticks", 0) < 1):
            raise ValueError("R2 cycle/order/warmup/bounded row observation mismatch")
        dispatch, observed = row.get("dispatch_ms"), row.get("observed_ms")
        if not finite(dispatch) or not finite(observed) or not 0 < dispatch <= observed < 5000:
            raise ValueError("R2 request/observation time is nonfinite or impossible")
        if any(not finite(row.get(key)) for key in ("scroll_y", "last_y", "last_h", "list_y", "list_h")) or abs(row["list_h"] - 400) > 2:
            raise ValueError("R2 viewport geometry missing or invalid")
        version = cycle + (operation >= 2)
        selected = 0 if operation in (0, 4) else count - 1
        if row.get("version") != version or row.get("selected") != selected:
            raise ValueError("R2 stale version or unchanged selection accepted")
        if operation < 3:
            expected_label = f"Updated Item {count-1} #{version}" if version else f"Item {count-1}"
            if (row["last"] != count - 1 or row.get("last_label") != expected_label
                    or abs(row["scroll_y"] - (count * 40 - 400)) > 2
                    or not 38 <= row["last_h"] <= 42 or row["last_y"] < row["list_y"] - 2
                    or row["last_y"] + row["last_h"] > row["list_y"] + row["list_h"] + 2):
                raise ValueError("R2 end row is stale/offscreen or scroll offset is wrong")
        elif row["first"] != 0 or abs(row["scroll_y"]) > 2:
            raise ValueError("R2 top request did not return to row zero")
    return rows


def statistics_for(rows):
    return [{"operation": name, **{metric: distribution([r[metric] for r in rows if r["operation"] == name and not r["warmup"]])
        for metric in ("dispatch_ms", "observed_ms")}} for name in OPERATIONS]


def inspect_images(prefix):
    tokens = json.loads((ROOT / "fixtures/tokens.json").read_text(encoding="utf-8"))
    images = []
    for suffix in ("top", "end"):
        png = Path(str(prefix) + "-" + suffix + ".png")
        source = png if png.exists() else png.with_suffix(".ppm")
        w, h, pixels = read_rgb(source)
        if (w, h) != (1440, 900):
            raise ValueError("R2 screenshot size differs")
        for x, y, color in [(1430, 890, tokens["dark"]["background"]), (1400, 120, tokens["dark"]["surface"]), (273, 255, "#a778ed")]:
            if "#" + pixels[(y * w + x) * 3:(y * w + x) * 3 + 3].hex() != color:
                raise ValueError("R2 screenshot token probe differs")
        if source.suffix == ".ppm":
            write_png(png, w, h, pixels)
        images.append(dict(capture=suffix, path=str(png), sha256=runner.sha256(png)))
    return images


def collect(binary, output, framework, count, round_index, pilot, protocol):
    output.mkdir(parents=True, exist_ok=False)
    prefix = output / FRAMEWORKS[framework]
    command = [str(binary), "--runtime-list", str(prefix), str(count)] + (["--pilot"] if pilot else [])
    receipt = output / "process.json"
    code = runner.main(["--id", f"r2-{round_index}-{FRAMEWORKS[framework]}-{count}", "--framework", framework,
        "--workload", "r2-list-pilot" if pilot else "r2-list-request-observed-v1", "--configuration", "Release",
        "--compiler", "MSVC-19.44", "--environment", str(ROOT / "benchmarks/results/environments/windows-2026-10-27-hardware.json"),
        "--timeout", "180", "--output", str(receipt), "--", *command])
    result = dict(framework=framework, count=count, round=round_index, pilot=pilot, status="failed",
        protocol_sha256=runner.sha256(protocol), receipt=str(receipt), receipt_sha256=runner.sha256(receipt))
    try:
        record = json.loads(receipt.read_text(encoding="utf-8"))
        if code or record["status"] != "passed" or record["source_changed_during_run"] or record["executable_changed_during_run"]:
            raise ValueError("R2 stable successful process required")
        data_path = Path(str(prefix) + "-list.json")
        rows = validate(json.loads(data_path.read_text(encoding="utf-8")), framework, count, pilot)
        images = inspect_images(prefix)
        with (output / "observations.csv").open("x", encoding="utf-8", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
            writer.writeheader()
            writer.writerows(rows)
        result.update(status="passed", data_path=str(data_path), data_sha256=runner.sha256(data_path),
            csv_sha256=runner.sha256(output / "observations.csv"), images=images,
            statistics=statistics_for(rows), executable=record["executable"], source_sha256=record["source_sha256"])
    except (OSError, ValueError, KeyError, TypeError) as error:
        result["failure"] = str(error)
    with (output / "evidence.json").open("x", encoding="utf-8") as stream:
        json.dump(result, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    print(json.dumps({"framework": framework, "count": count, "round": round_index, "status": result["status"], "failure": result.get("failure")}), flush=True)
    return result


def summarize(results, rounds):
    groups = []
    for framework in FRAMEWORKS:
        for count in (10000, 100000):
            group = [r for r in results if r["framework"] == framework and r["count"] == count]
            passed = [r for r in group if r["status"] == "passed"]
            valid = len(group) == rounds and len(passed) == rounds and {r["round"] for r in group} == set(range(1, rounds + 1))
            groups.append(dict(framework=framework, count=count, status="passed" if valid else "failed", attempts=len(group), passed=len(passed),
                failures=[dict(round=r["round"], failure=r.get("failure")) for r in group if r["status"] != "passed"],
                pooled_statistics=statistics_for([row for r in passed for row in json.loads(Path(r["data_path"]).read_text(encoding="utf-8"))["samples"]]) if valid else None,
                runs=[dict(round=r["round"], statistics=r["statistics"], evidence=str(Path(r["receipt"]).parent / "evidence.json")) for r in passed]))
    return dict(schema_version=1, status="passed" if len(results) == 8 * rounds and all(g["status"] == "passed" for g in groups) else "failed",
        results=groups, ranking_allowed=False, cpu_frame_ms=None, gpu_ms=None, input_to_display_ms=None,
        scope="Per-process, correlated R2 request/observed timings; not CPU frame, GPU or display latency")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--qt-prefix", type=Path, required=True)
    parser.add_argument("--pilot", action="store_true")
    args = parser.parse_args(argv)
    protocol_path = ROOT / "fixtures/runtime-list.json"
    protocol = json.loads(protocol_path.read_text(encoding="utf-8"))
    if (protocol["case_id"] != "r2-list-request-observed-v1" or protocol["operations"] != OPERATIONS
            or protocol["frameworks"] != list(FRAMEWORKS) or protocol["counts"] != [10000, 100000]
            or (protocol["warmup_cycles"], protocol["sample_cycles"], protocol["process_rounds"]) != (30, 300, 3)):
        raise ValueError("Unexpected R2 protocol")
    dirty = runner.git(ROOT, "status", "--porcelain", "--", *runner.SOURCE_DIRS, *runner.SOURCE_FILES)
    if dirty is None or dirty:
        raise ValueError("Commit R2 source before collecting observations")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    qt = args.qt_prefix.resolve()
    os.environ["PATH"] = str(qt / "bin") + os.pathsep + os.environ.get("PATH", "")
    os.environ["QT_PLUGIN_PATH"] = str(qt / "plugins")
    os.environ["QML2_IMPORT_PATH"] = str(qt / "qml")
    before = runner.source_manifest(ROOT)
    results = []
    rounds = 1 if args.pilot else 3
    for r, framework, count in schedule(list(FRAMEWORKS), [10000, 100000], rounds):
        binary = (args.build / "benchmarks/competitors" / framework / "Release" / ("gui_competitor_" + FRAMEWORKS[framework] + ".exe")).resolve()
        results.append(collect(binary, output / f"round-{r:02d}" / FRAMEWORKS[framework] / str(count), framework, count, r, args.pilot, protocol_path))
        if runner.source_manifest(ROOT) != before:
            break
    summary = summarize(results, rounds)
    summary.update(pilot=args.pilot, protocol_sha256=runner.sha256(protocol_path), source_changed_during_matrix=before != runner.source_manifest(ROOT),
        uniform_executables=all(len({r["executable"]["sha256"] for r in results if r["framework"] == f and r["status"] == "passed"}) == 1 for f in FRAMEWORKS))
    if summary["source_changed_during_matrix"] or not summary["uniform_executables"]:
        summary["status"] = "invalid" if summary["source_changed_during_matrix"] else "failed"
    with (output / "summary.json").open("x", encoding="utf-8") as stream:
        json.dump(summary, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    print(json.dumps({"status": summary["status"], "summary": str(output / "summary.json")}), flush=True)
    return 0 if summary["status"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
